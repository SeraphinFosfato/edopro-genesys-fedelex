// FASE 131b (D-146): finestra «Segnala un problema». Cosa parte e come si ripulisce: segnalazione.h; quando scatta una
// proposta: rilevamento_blocco.h. Qui solo GUI, cattura in memoria e invio. Contratto: design/judge/ponte.md (nel vault).
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include <irrlicht.h>
#include "client_update_version.h"
#include "client_updater.h"
#include "config.h"
#include "data_manager.h"
#include "file_stream.h"
#include "fmt.h"
#include "game.h"
#include "game_config.h"
#include "logging.h"
#include "menu_handler.h"
#include "replay.h"
#include "replay_mode.h"
#include "title_checkin.h"
#include "utils.h"
#if EDOPRO_ANDROID
#include "Android/porting_android.h"
#elif EDOPRO_WINDOWS
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

namespace ygo {

namespace {
constexpr irr::u32 LATO_MAX = 1280; // D-146: lato lungo delle schermate
constexpr size_t SCHERMATA_MAX_BYTE = 1024 * 1024; // tetto del bot per schermata
constexpr size_t REPLAY_MAX_BYTE = 512 * 1024; // stesso tetto del replay del Judge

long long NowMs() {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::string JStr(const nlohmann::json& j, const char* key) {
	return (j.is_object() && j.contains(key) && j[key].is_string()) ? j[key].get<std::string>() : std::string{};
}

// Punto unico in cui andra' il suono (Sound Design): nel client non esiste ancora un ponte di eventi `momento`.
void Momento(const char* /*nome*/) {}

const char* Piattaforma() {
#if EDOPRO_ANDROID
	return "android";
#elif EDOPRO_WINDOWS
	return "windows";
#else
	return "linux";
#endif
}

std::string VersioneOs() {
#if EDOPRO_ANDROID
	return "Android " + porting::getAndroidVersion();
#elif EDOPRO_WINDOWS
	using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
	OSVERSIONINFOW vi{};
	vi.dwOSVersionInfoSize = sizeof(vi);
	if(const auto mod = GetModuleHandleW(L"ntdll.dll"))
		if(const auto fn = reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(GetProcAddress(mod, "RtlGetVersion"))))
			if(fn(&vi) == 0)
				return "Windows " + std::to_string(vi.dwMajorVersion) + "." + std::to_string(vi.dwMinorVersion) + "." + std::to_string(vi.dwBuildNumber);
	return "Windows";
#else
	utsname u{}; // senza nodename: il nome della macchina non esce
	if(uname(&u) == 0)
		return std::string(u.sysname) + " " + u.release + " " + u.machine;
	return "Linux";
#endif
}

bool LeggiFile(const epro::path_string& path, std::string& out) {
	FileStream f{ path, FileStream::in | FileStream::binary };
	if(f.fail())
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

// Chiusura precedente (D-146): il file `chiusura_pulita` dice "no" mentre il client gira e "si" dopo l'uscita ordinata;
// assente = prima esecuzione. Su Android il sistema chiude l'app senza avviso a ogni uscita dai recenti: li' non si usa.
[[maybe_unused]] bool g_chiusura_precedente_non_pulita = false;
#if !EDOPRO_ANDROID
void ScriviMarcatore(const char* valore) {
	FileStream f{ EPRO_TEXT("chiusura_pulita"), FileStream::out | FileStream::trunc };
	if(f.good())
		f << valore;
}
#endif
}

void SegnalaAvvioClient() {
	// una riga per avvio: le righe d'errore allegate a una segnalazione dicono da quale build vengono
	ErrorLog(epro::format("Avvio del client: " CLIENT_RELEASE_TAG ", build {} (EDOPro {}.{}.{}, {})", update::CLIENT_UPDATE_VERSION, EDOPRO_VERSION_MAJOR, EDOPRO_VERSION_MINOR, EDOPRO_VERSION_PATCH, Piattaforma()));
#if !EDOPRO_ANDROID
	std::string prev;
	LeggiFile(EPRO_TEXT("chiusura_pulita"), prev);
	g_chiusura_precedente_non_pulita = prev == "no";
	ScriviMarcatore("no");
#endif
}

void SegnalaChiusuraPulita() {
#if !EDOPRO_ANDROID
	ScriviMarcatore("si");
#endif
}

std::string Game::SegnalaHashHex(const std::wstring& text) { // identifica lo stesso messaggio senza conservarne il testo
	unsigned long long h = 1469598103934665603ull;
	for(const auto c : text)
		h = (h ^ static_cast<unsigned long long>(c)) * 1099511628211ull;
	char buf[20];
	std::snprintf(buf, sizeof(buf), "%08llx", h & 0xffffffffull);
	return buf;
}

std::string Game::SegnalaNomeSchermata(irr::gui::IGUIElement* win) {
	if(win == wMainMenu) return "menu";
	if(win == wLanWindow) return "lan";
	if(win == wCreateHost) return "crea_stanza";
	if(win == wReplay) return "replay";
	if(win == wSinglePlay) return "singolo";
	if(win == wPlayer) return "giocatore";
	if(win == wTitleAuth) return "login";
	if(win == wSegnala) return "segnala";
	return "finestra";
}

void Game::SegnalaEvento(EventoTipo tipo, const std::string& nome, const std::string& esito) {
	if(tipo == EventoTipo::Schermata && nome == "segnala")
		return; // la finestra della segnalazione non e' un passaggio da contare
	std::lock_guard<epro::mutex> lck(segnala_mutex);
	segnala_pending.push_back({ NowMs(), tipo, nome, esito });
}

void Game::PopulateSegnalaWindow() {
	wSegnala = env->addWindow(Scale(280, 15, 750, 625), false, L"Segnala un problema");
	wSegnala->getCloseButton()->setVisible(false);
	wSegnala->setVisible(false);
	stSegnalaDomanda = env->addStaticText(L"", Scale(20, 35, 450, 100), false, true, wSegnala);
	btnSegnalaSi = env->addButton(Scale(20, 110, 110, 135), wSegnala, BUTTON_SEGNALA_SI, L"Sì");
	btnSegnalaNo = env->addButton(Scale(120, 110, 340, 135), wSegnala, BUTTON_SEGNALA_NO, L"No, è un'altra cosa…");
	btnSegnalaNonOra = env->addButton(Scale(350, 110, 450, 135), wSegnala, BUTTON_SEGNALA_NONORA, L"Non ora");
	stSegnalaCat = env->addStaticText(L"Che problema hai?", Scale(20, 32, 450, 52), false, false, wSegnala);
	cbSegnalaCat = env->addComboBox(Scale(20, 54, 450, 79), wSegnala);
	stSegnalaAltro = env->addStaticText(L"Descrivi il problema (al massimo 500 caratteri). Non scrivere dati personali tuoi o di altri che non servono.", Scale(20, 84, 450, 118), false, true, wSegnala);
	ebSegnalaAltro = env->addEditBox(L"", Scale(20, 120, 450, 145), true, wSegnala);
	ebSegnalaAltro->setMax(500);
	stSegnalaPassi = env->addStaticText(L"Cosa stavi facendo? (facoltativo)", Scale(20, 150, 450, 170), false, false, wSegnala);
	ebSegnalaPassi = env->addEditBox(L"", Scale(20, 172, 450, 222), true, wSegnala);
	ebSegnalaPassi->setMultiLine(true);
	ebSegnalaPassi->setWordWrap(true);
	ebSegnalaPassi->setMax(1500);
	stSegnalaCorr = env->addStaticText(L"Cosa è successo davvero?", Scale(20, 226, 450, 246), false, false, wSegnala);
	ebSegnalaCorr = env->addEditBox(L"", Scale(20, 248, 450, 298), true, wSegnala);
	ebSegnalaCorr->setMultiLine(true);
	ebSegnalaCorr->setWordWrap(true);
	ebSegnalaCorr->setMax(1500);
	stSegnalaElenco = env->addStaticText(L"", Scale(20, 304, 450, 394), false, true, wSegnala);
	for(int i = 0; i < 3; ++i) {
		imgSegnala[i] = env->addImage(Scale(20 + 148 * i, 398, 20 + 148 * i + 136, 398 + 77), wSegnala);
		imgSegnala[i]->setScaleImage(true);
		btnSegnalaTogli[i] = env->addButton(Scale(20 + 148 * i, 478, 20 + 148 * i + 136, 498), wSegnala, BUTTON_SEGNALA_TOGLI0 + i, L"Togli questa");
	}
	stSegnalaStato = env->addStaticText(L"", Scale(20, 502, 450, 548), false, true, wSegnala);
	btnSegnalaSend = env->addButton(Scale(20, 556, 140, 582), wSegnala, BUTTON_SEGNALA_SEND, L"Invia");
	btnSegnalaRetry = env->addButton(Scale(20, 556, 140, 582), wSegnala, BUTTON_SEGNALA_RETRY, L"Riprova");
	btnSegnalaNoAtt = env->addButton(Scale(150, 556, 300, 582), wSegnala, BUTTON_SEGNALA_NOATT, L"Senza allegati");
	btnSegnalaClose = env->addButton(Scale(340, 556, 450, 582), wSegnala, BUTTON_SEGNALA_CLOSE, L"Chiudi");
	// In partita e nel replay: segnalibro attaccato al bordo destro, a metà altezza (sopra finiscono fasi e orologio del
	// match, sotto ci sono chat e FPS), che apre un pannello alla sua sinistra. Forma chiesta dall'utente il 2026-12-23:
	// prima stava sotto «Abbandona» e copriva «Chain: OFF», poi in alto a destra.
	{
		// linguetta coi soli angoli sinistri arrotondati e senza bordo a destra, così sembra uscire dal bordo della finestra;
		// dentro, asta chiara e drappo rosso con la coda a V. Texture in memoria come l'icona del profilo.
		constexpr int W = 48, H = 128, R = 16;
		const auto dentro = [&](int x, int y) {
			if(x < 0 || x >= W || y < 0 || y >= H)
				return false;
			const int cy = y < R ? R : (y >= H - R ? H - 1 - R : y);
			return x >= R || (x - R) * (x - R) + (y - cy) * (y - cy) <= R * R;
		};
		auto* img = driver->createImage(irr::video::ECF_A8R8G8B8, irr::core::dimension2du(W, H));
		img->fill(irr::video::SColor(0, 0, 0, 0));
		for(int y = 0; y < H; ++y)
			for(int x = 0; x < W; ++x) {
				if(!dentro(x, y))
					continue;
				const bool bordo = !dentro(x - 3, y) || !dentro(x, y - 3) || !dentro(x, y + 3);
				img->setPixel(x, y, bordo ? irr::video::SColor(230, 150, 160, 185) : irr::video::SColor(170 + 70 * x / W, 30, 34, 46));
			}
		for(int y = 38; y < 91; ++y)
			for(int x = 12; x < 17; ++x)
				img->setPixel(x, y, irr::video::SColor(255, 225, 225, 225));
		for(int y = 40; y < 69; ++y)
			for(int x = 17; x < 41 - std::max(0, 9 - std::abs(y - 54)); ++x)
				img->setPixel(x, y, irr::video::SColor(255, 215, 45, 45));
		auto* tex = driver->addTexture("segnala_segnalibro", img);
		img->drop();
		btnSegnalaDuel = env->addButton(Scale(1000, 288, 1024, 352), 0, BUTTON_SEGNALA_DUEL, L"");
		btnSegnalaDuel->setImage(tex);
		btnSegnalaDuel->setScaleImage(true);
		btnSegnalaDuel->setUseAlphaChannel(true);
		btnSegnalaDuel->setDrawBorder(false);
	}
	wSegnalaLato = env->addStaticText(L"", Scale(824, 301, 996, 339), true, false, 0, -1, true);
	auto* btnLato = env->addButton(Scale(6, 6, 166, 32), wSegnalaLato, BUTTON_SEGNALA_LATO, L"Segnala un problema");
	for(irr::gui::IGUIElement* e : std::initializer_list<irr::gui::IGUIElement*>{ btnSegnalaDuel, wSegnalaLato, btnLato })
		e->setAlignment(irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE, irr::gui::EGUIA_SCALE);
	btnSegnalaDuel->setVisible(false);
	wSegnalaLato->setVisible(false);
}

void Game::SegnalaLayout() {
	const bool prop = segnala_fase == 1, form = segnala_fase == 2;
	const bool altro = form && segnala_cat_ok && cbSegnalaCat->getSelected() >= 0 && static_cast<size_t>(cbSegnalaCat->getSelected()) == segnala_cat.size();
	for(irr::gui::IGUIElement* e : std::initializer_list<irr::gui::IGUIElement*>{ stSegnalaDomanda, btnSegnalaSi, btnSegnalaNo, btnSegnalaNonOra })
		e->setVisible(prop);
	for(irr::gui::IGUIElement* e : std::initializer_list<irr::gui::IGUIElement*>{ stSegnalaCat, cbSegnalaCat, stSegnalaPassi, ebSegnalaPassi, stSegnalaElenco, stSegnalaStato, btnSegnalaNoAtt, btnSegnalaClose })
		e->setVisible(form);
	stSegnalaAltro->setVisible(altro);
	ebSegnalaAltro->setVisible(altro);
	stSegnalaCorr->setVisible(form && segnala_corretta);
	ebSegnalaCorr->setVisible(form && segnala_corretta);
	// L'avviso sugli allegati (testo di «Legale») e' lungo: senza il campo della correzione ne prende il posto,
	// con il campo i due riquadri a piu' righe si accorciano.
	const bool corr = form && segnala_corretta;
	ebSegnalaPassi->setRelativePosition(Scale(20, 172, 450, corr ? 207 : 222));
	stSegnalaCorr->setRelativePosition(Scale(20, 211, 450, 229));
	ebSegnalaCorr->setRelativePosition(Scale(20, 231, 450, 266));
	stSegnalaElenco->setRelativePosition(Scale(20, corr ? 270 : 226, 450, 394));
	btnSegnalaSend->setVisible(form && !segnala_cat_fail);
	btnSegnalaSend->setEnabled(segnala_cat_ok && !segnala_invio);
	btnSegnalaRetry->setVisible(form && segnala_cat_fail);
	btnSegnalaNoAtt->setText(segnala_dati.senza_allegati ? L"Con allegati" : L"Senza allegati");
	stSegnalaElenco->setText(ElencoAllegati(segnala_dati).data());
	for(int i = 0; i < 3; ++i) {
		const bool has = form && !segnala_dati.senza_allegati && static_cast<size_t>(i) < segnala_dati.schermate.size();
		imgSegnala[i]->setVisible(has);
		btnSegnalaTogli[i]->setVisible(has);
	}
}

void Game::SegnalaRicostruisciAnteprime() {
	auto* driver = device->getVideoDriver();
	for(int i = 0; i < 3; ++i)
		if(texSegnala[i]) {
			imgSegnala[i]->setImage(nullptr);
			driver->removeTexture(texSegnala[i]);
			texSegnala[i] = nullptr;
		}
	static unsigned contatore = 0;
	for(size_t i = 0; i < 3 && i < segnala_dati.schermate.size(); ++i) {
		const auto& jpg = segnala_dati.schermate[i];
		auto* rf = filesystem->createMemoryReadFile(jpg.data(), static_cast<irr::s32>(jpg.size()), "segnala.jpg", false);
		if(!rf)
			continue;
		auto* img = driver->createImageFromFile(rf);
		rf->drop();
		if(!img)
			continue;
		texSegnala[i] = driver->addTexture(irr::io::path(("segnala_anteprima_" + std::to_string(++contatore)).data()), img);
		img->drop();
		imgSegnala[i]->setImage(texSegnala[i]);
	}
}

// Cattura la sola finestra del client (framebuffer del driver), ridotta a 1280 px sul lato lungo, JPEG in memoria:
// nessun file, nemmeno temporaneo (D-146).
bool Game::SegnalaCattura(IpotesiBlocco ip, long long t_ms) {
	auto* driver = device->getVideoDriver();
	auto* shot = driver->createScreenShot();
	if(!shot)
		return false;
	const auto dim = shot->getDimension();
	if(dim.Width == 0 || dim.Height == 0) {
		shot->drop();
		return false;
	}
	const float f = std::min(1.0f, static_cast<float>(LATO_MAX) / static_cast<float>(std::max(dim.Width, dim.Height)));
	const irr::core::dimension2d<irr::u32> out(std::max<irr::u32>(1, static_cast<irr::u32>(dim.Width * f)), std::max<irr::u32>(1, static_cast<irr::u32>(dim.Height * f)));
	auto* ridotta = driver->createImage(shot->getColorFormat(), out);
	if(ridotta)
		shot->copyToScaling(ridotta);
	shot->drop();
	if(!ridotta)
		return false;
	Schermata s;
	s.t_ms = t_ms;
	s.ipotesi = ip;
	// Il libjpeg di Irrlicht chiama exit() se il file in memoria si riempie: il buffer e' quello del JPEG peggiore
	// (3 byte per pixel, misura di libjpeg-turbo), il tetto del bot si controlla dopo. Provato il 2026-12-23.
	std::vector<unsigned char> buf(static_cast<size_t>(out.Width + 15) / 16 * 16 * ((out.Height + 15) / 16 * 16) * 3 + 2048);
	for(const irr::u32 qualita : { 80u, 60u, 40u }) { // se non entra nel tetto del bot si riprova piu' compressa
		auto* wf = filesystem->createMemoryWriteFile(buf.data(), static_cast<irr::s32>(buf.size()), "segnala.jpg", false);
		if(!wf)
			break;
		const bool ok = driver->writeImageToFile(ridotta, wf, qualita);
		const auto n = static_cast<size_t>(wf->getPos());
		wf->drop();
		if(ok && n > 3 && n <= SCHERMATA_MAX_BYTE && buf[0] == 0xff && buf[1] == 0xd8 && buf[2] == 0xff) {
			buf.resize(n);
			s.jpeg = std::move(buf);
			break;
		}
	}
	ridotta->drop();
	if(s.jpeg.empty())
		return false;
	blocco.AggiungiSchermata(std::move(s));
	return true;
}

void Game::SegnalaApri(IpotesiBlocco ip) {
	if(gGameConfig->titleCredential.empty()) {
		PopupMessage(L"Per segnalare un problema serve prima il login con la chiave di licenza.");
		return;
	}
	segnala_ip = ip;
	segnala_corretta = false;
	segnala_invio = false;
	segnala_cat_ok = segnala_cat_fail = false;
	segnala_cat.clear();
	cbSegnalaCat->clear();
	segnala_cat_sel = -2;
	segnala_dati = Segnalazione{};
	auto& d = segnala_dati;
	d.piattaforma = Piattaforma();
	d.versione_os = VersioneOs();
#if EDOPRO_ANDROID
	d.dispositivo = porting::getDeviceModel();
#endif
	d.versione_client = epro::format(CLIENT_RELEASE_TAG " build {} (EDOPro {}.{}.{})", update::CLIENT_UPDATE_VERSION, EDOPRO_VERSION_MAJOR, EDOPRO_VERSION_MINOR, EDOPRO_VERSION_PATCH);
	d.dove = dInfo.isReplay ? "Replay" : dInfo.isInDuel ? "Partita" : wMainMenu->isVisible() ? "Menu principale" : "Altra schermata";
	{ // registro degli errori: ultime righe, ripulito, mai oltre il tetto del bot
		std::string log;
		LeggiFile(EPRO_TEXT("error.log"), log);
		const std::vector<std::string> segreti{ gGameConfig->titleCredential };
		log = UltimeRighe(PulisciLog(UltimeRighe(log, LOG_RIGHE_MAX, 8 * LOG_RAW_MAX), segreti), LOG_RIGHE_MAX, LOG_RAW_MAX);
		if(!log.empty())
			d.log_gzip = GzipStored(log);
	}
	if(!blocco.Eventi().empty())
		d.eventi_json = blocco.EventiJson();
	if(dInfo.isReplay) { // replay in visione: il file aperto (gia' oscurato). Per una partita in corso non c'e' un replay da leggere
		const auto name = ReplayMode::cur_replay.GetReplayName();
		std::string rep;
		if(!name.empty() && (LeggiFile(name, rep) || LeggiFile(Replay::GetReplayFilePath(name), rep)) && !rep.empty() && rep.size() <= REPLAY_MAX_BYTE)
			d.replay = std::move(rep);
	}
	for(const auto& s : blocco.Schermate())
		d.schermate.push_back(s.jpeg);
	segnala_fase = ip == IpotesiBlocco::Nessuna ? 2 : 1;
	if(segnala_fase == 1)
		stSegnalaDomanda->setText((std::wstring(IpotesiDomanda(ip)) + L"\nIl client ha notato che potresti essere bloccato. Questa stima è fatta sul tuo dispositivo e parte solo se invii la segnalazione.").data());
	ebSegnalaAltro->setText(L"");
	ebSegnalaPassi->setText(L"");
	ebSegnalaCorr->setText(L"");
	stSegnalaStato->setText(L"Carico le categorie…");
	QueuePlayerApi("segnala_cat", "GET", "/v1/client/bug-reports/categorie");
	SegnalaRicostruisciAnteprime();
	SegnalaLayout();
	if(!wSegnala->isVisible()) {
		wSegnala->setRelativePosition(segnala_fase == 1 ? Scale(280, 150, 750, 330) : Scale(280, 15, 750, 625));
		segnala_torna_menu = wMainMenu->isVisible();
		if(segnala_torna_menu)
			HideElement(wMainMenu);
		ShowElement(wSegnala);
	}
	Momento("segnala_apri");
}

void Game::SegnalaChiudi() {
	// chiudere o rifiutare senza inviare cancella le schermate (D-146, condizione di Legale)
	blocco.RifiutaProposta();
	segnala_ip_attesa = IpotesiBlocco::Nessuna; // chi ha appena chiuso la finestra non la rivede subito
	segnala_dati = Segnalazione{};
	SegnalaRicostruisciAnteprime();
	segnala_fase = 0;
	segnala_invio = false;
	if(wSegnala->isVisible())
		HideElement(wSegnala);
	if(segnala_torna_menu)
		ShowElement(wMainMenu);
	segnala_torna_menu = false;
}

void Game::SegnalaFrame(bool logged) {
	if(!segnala_avvio_notato) {
		segnala_avvio_notato = true;
		SegnalaEvento(EventoTipo::Avvio, g_chiusura_precedente_non_pulita ? "chiusura_non_pulita" : "avvio_pulito");
	}
	if(gClientUpdater) { // esito dei tentativi di aggiornamento: una transizione = un evento
		const bool fail = gClientUpdater->UpdateFailed(), ok = gClientUpdater->UpdateDownloaded();
		if(!segnala_upd_noto) {
			segnala_upd_noto = true; // lo stato iniziale non e' un evento
			segnala_upd_fail = fail;
			segnala_upd_ok = ok;
		}
		if(fail && !segnala_upd_fail)
			SegnalaEvento(EventoTipo::Aggiornamento, "installa", "fallito");
		if(ok && !segnala_upd_ok)
			SegnalaEvento(EventoTipo::Aggiornamento, "installa", "riuscito");
		segnala_upd_fail = fail;
		segnala_upd_ok = ok;
	}
	std::vector<EventoBlocco> eventi;
	{
		std::lock_guard<epro::mutex> lck(segnala_mutex);
		eventi.swap(segnala_pending);
	}
	for(auto& e : eventi) {
		const auto ip = blocco.Registra(e);
		if(ip == IpotesiBlocco::Nessuna)
			continue;
		if(ip != IpotesiBlocco::AvvioInterrotto) // all'avvio non c'e' ancora niente da vedere
			SegnalaCattura(ip, e.t_ms);
		segnala_ip_attesa = ip;
	}
	// La proposta non si apre in mezzo al campo: aspetta la fine della partita (o del replay) e il login.
	if(segnala_ip_attesa != IpotesiBlocco::Nessuna && logged && segnala_fase == 0 && !dInfo.isInDuel) {
		const auto ip = segnala_ip_attesa;
		segnala_ip_attesa = IpotesiBlocco::Nessuna;
		SegnalaApri(ip);
	}
	const bool bandierina = logged && (dInfo.isInDuel || dInfo.isReplay) && !dInfo.isSingleMode && segnala_fase == 0;
	btnSegnalaDuel->setVisible(bandierina);
	if(!bandierina)
		wSegnalaLato->setVisible(false);
	if(segnala_fase == 2 && cbSegnalaCat->getSelected() != segnala_cat_sel) {
		segnala_cat_sel = cbSegnalaCat->getSelected();
		SegnalaLayout();
	}
}

void Game::OnSegnalaButton(int id) {
	switch(id) {
	case BUTTON_SEGNALA_DUEL:
		wSegnalaLato->setVisible(!wSegnalaLato->isVisible());
		break;
	case BUTTON_SEGNALA_MENU:
	case BUTTON_SEGNALA_LATO:
		wSegnalaLato->setVisible(false);
		if(segnala_fase == 0)
			SegnalaApri(IpotesiBlocco::Nessuna);
		break;
	case BUTTON_SEGNALA_SI:
	case BUTTON_SEGNALA_NO:
		segnala_corretta = id == BUTTON_SEGNALA_NO;
		segnala_fase = 2;
		wSegnala->setRelativePosition(Scale(280, 15, 750, 625));
		if(segnala_cat_ok && id == BUTTON_SEGNALA_SI) { // la categoria piu' vicina all'ipotesi confermata
			const char* cod = segnala_ip == IpotesiBlocco::AggiornamentoFallito ? "aggiornamento" : segnala_ip == IpotesiBlocco::AvvioInterrotto ? "si_chiude" : "";
			for(size_t i = 0; i < segnala_cat.size(); ++i)
				if(segnala_cat[i].first == cod)
					cbSegnalaCat->setSelected(static_cast<irr::s32>(i));
		}
		SegnalaLayout();
		break;
	case BUTTON_SEGNALA_NONORA:
	case BUTTON_SEGNALA_CLOSE:
		SegnalaChiudi();
		break;
	case BUTTON_SEGNALA_RETRY:
		segnala_cat_fail = false;
		stSegnalaStato->setText(L"Carico le categorie…");
		QueuePlayerApi("segnala_cat", "GET", "/v1/client/bug-reports/categorie");
		SegnalaLayout();
		break;
	case BUTTON_SEGNALA_NOATT:
		segnala_dati.senza_allegati = !segnala_dati.senza_allegati;
		SegnalaLayout();
		break;
	case BUTTON_SEGNALA_TOGLI0:
	case BUTTON_SEGNALA_TOGLI1:
	case BUTTON_SEGNALA_TOGLI2: {
		const auto i = static_cast<size_t>(id - BUTTON_SEGNALA_TOGLI0);
		if(i < segnala_dati.schermate.size()) {
			segnala_dati.schermate.erase(segnala_dati.schermate.begin() + static_cast<std::ptrdiff_t>(i));
			blocco.TogliSchermata(i);
			SegnalaRicostruisciAnteprime();
			SegnalaLayout();
		}
		break;
	}
	case BUTTON_SEGNALA_SEND: {
		const auto sel = cbSegnalaCat->getSelected();
		if(!segnala_cat_ok || segnala_invio)
			break;
		if(sel < 0) {
			stSegnalaStato->setText(L"Scegli che problema hai.");
			break;
		}
		auto d = segnala_dati;
		d.passi = Utils::ToUTF8IfNeeded(ebSegnalaPassi->getText());
		if(d.passi.empty())
			d.passi = "(nessuna descrizione)";
		if(static_cast<size_t>(sel) == segnala_cat.size()) {
			d.categoria = "altro";
			d.categoria_altro = Utils::ToUTF8IfNeeded(ebSegnalaAltro->getText());
			if(d.categoria_altro.empty()) {
				stSegnalaStato->setText(L"Descrivi il problema nel campo qui sopra.");
				break;
			}
		} else
			d.categoria = segnala_cat[sel].first;
		if(segnala_ip != IpotesiBlocco::Nessuna) {
			d.ha_ipotesi = true;
			d.ipotesi = { IpotesiCodice(segnala_ip), segnala_corretta ? "corretta" : "confermata",
				segnala_corretta ? std::string(Utils::ToUTF8IfNeeded(ebSegnalaCorr->getText())) : std::string() };
		}
		segnala_invio = true;
		stSegnalaStato->setText(L"Invio in corso…");
		SegnalaLayout();
		QueuePlayerApi("segnala_send", "POST", "/v1/client/bug-reports", CostruisciCorpo(d));
		break;
	}
	}
}

void Game::OnSegnalaApi(const TitleCheckin::ApiResult& r) {
	const auto j = nlohmann::json::parse(r.body, nullptr, false);
	const bool ok = r.transport_ok && r.status_code >= 200 && r.status_code < 300;
	if(r.tag == "segnala_cat") {
		if(segnala_fase == 0)
			return;
		if(!ok || !j.is_array()) {
			segnala_cat_fail = true;
			stSegnalaStato->setText(L"Non riesco a contattare il server. Riprova fra poco.");
			SegnalaLayout();
			return;
		}
		segnala_cat.clear();
		cbSegnalaCat->clear();
		for(const auto& c : j) {
			const auto cod = JStr(c, "codice"), txt = JStr(c, "testo");
			if(cod.empty() || txt.empty() || cod == "altro")
				continue;
			segnala_cat.emplace_back(cod, Utils::ToUnicodeIfNeeded(txt));
			cbSegnalaCat->addItem(segnala_cat.back().second.data());
		}
		cbSegnalaCat->addItem(L"Altro…");
		cbSegnalaCat->setSelected(-1);
		segnala_cat_ok = true;
		segnala_cat_fail = false;
		stSegnalaStato->setText(L"");
		SegnalaLayout();
		return;
	}
	segnala_invio = false;
	if(ok) {
		Momento("segnala_inviata");
		blocco.Svuota(); // eventi e schermate: dopo l'invio non restano
		SegnalaChiudi();
		PopupMessage(L"Segnalazione inviata. Grazie!");
		return;
	}
	const auto code = r.transport_ok ? JStr(j, "error") : std::string();
	const auto msg = JStr(j, "messaggio");
	if(r.status_code == 413 || code == "troppo_grande")
		stSegnalaStato->setText(L"La segnalazione è troppo grande. Premi «Senza allegati» e invia di nuovo.");
	else if(code == "attesa" && !msg.empty())
		stSegnalaStato->setText(Utils::ToUnicodeIfNeeded(msg).data());
	else if(r.transport_ok && r.status_code == 400)
		stSegnalaStato->setText(L"La segnalazione non è valida: controlla i campi e riprova.");
	else
		stSegnalaStato->setText(L"Non riesco a inviare la segnalazione. Controlla la connessione e riprova: non viene salvata.");
	SegnalaLayout();
}

}
