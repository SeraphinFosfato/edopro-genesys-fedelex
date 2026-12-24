#include <cmath>
#include <algorithm>
// FASE 98C: pannello del player (profilo, pubblicazioni, "Pubblica un deck",
// replay cloud). Contratto client -> bot: PHASES.md FASE 98 "Contratto bot ->
// client/web". Tutti i testi sono letterali (niente strings.conf, stessa
// ragione di wTitleAuth). Una richiesta alla volta (TitleCheckin::StartApiRequest),
// le altre aspettano in coda.
#include <algorithm>
#include <nlohmann/json.hpp>
#include <irrlicht.h>
#include <chrono>
#ifdef _WIN32
// Come title_store.cpp e banlist_updater.cpp: senza LEAN_AND_MEAN windows.h tira
// dentro winsock.h, che poi si scontra con winsock2.h (build Windows rotta dal 2026-11-20).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <sys/stat.h>
#include <sys/types.h>
#include <string>
#if defined(_WIN32)
#include <sys/utime.h>
#else
#include <utime.h>
#endif
#include "Base64.h"
#include "cloud_decks.h"
#include "sha256.h"
#include "data_manager.h"
#include "deck_manager.h"
#include "deep_link.h"
#include "file_stream.h"
#include "fmt.h"
#include "game.h"
#include "game_config.h"
#include "judge_client.h"
#include "duelclient.h"
#include "replay_mode.h"
#include "logging.h"
#include "menu_handler.h"
#include "replay.h"
#include "title_checkin.h"
#include "title_store.h"
#include "utils.h"

namespace ygo {

namespace {
constexpr size_t MAX_ATTACHED_REPLAY = 64u * 1024u; // regole numeriche: replay allegato <= 64 KB .yrpX
constexpr size_t EDIT_REMOVE = 1; // indici fissi nel combo replay in modifica (98L)
const wchar_t* const GENERIC_ERROR = L"Qualcosa è andato storto, riprova";

std::string JStr(const nlohmann::json& j, const char* key) {
	return (j.is_object() && j.contains(key) && j[key].is_string()) ? j[key].get<std::string>() : std::string{};
}
long long JNum(const nlohmann::json& j, const char* key) {
	return (j.is_object() && j.contains(key) && j[key].is_number()) ? j[key].get<long long>() : 0;
}
std::wstring W(const std::string& s) {
	return Utils::ToUnicodeIfNeeded(s);
}

std::wstring LogoutAccount(const std::string& nick) {
	return nick.empty() ? L"questo account" : W(nick);
}

// Contratto: il client mostra `messaggio` solo per limite_totale e
// limite_giornaliero e replay_non_pubblicabile; ogni altro errore e' la frase generica.
std::wstring ErrorText(const TitleCheckin::ApiResult& r) {
	if(r.transport_ok) {
		auto j = nlohmann::json::parse(r.body, nullptr, false);
		const auto code = JStr(j, "error");
		const auto msg = JStr(j, "messaggio");
		if((code == "limite_totale" || code == "limite_giornaliero" || code == "replay_non_pubblicabile" || code == "troppo_presto") && !msg.empty())
			return W(msg);
	}
	return GENERIC_ERROR;
}

bool Ok(const TitleCheckin::ApiResult& r) {
	return r.transport_ok && r.status_code >= 200 && r.status_code < 300;
}

long long NowMs() {
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool LocalMtime(const epro::path_string& path, long long& out) {
#if defined(_WIN32)
	struct _stat64i32 st;
	if(_wstat(path.data(), &st) != 0)
#else
	struct stat st;
	if(stat(path.data(), &st) != 0)
#endif
		return false;
	out = static_cast<long long>(st.st_mtime);
	return true;
}

void SetLocalMtime(const epro::path_string& path, long long t) {
#if defined(_WIN32)
	struct _utimbuf b { static_cast<time_t>(t), static_cast<time_t>(t) };
	_wutime(path.data(), &b);
#else
	struct utimbuf b { static_cast<time_t>(t), static_cast<time_t>(t) };
	utime(path.data(), &b);
#endif
}

std::wstring Slot(const nlohmann::json& slots, const char* key, const wchar_t* label) {
	const auto& s = slots.is_object() && slots.contains(key) ? slots[key] : nlohmann::json();
	return epro::format(L"{} {}/{}", label, JNum(s, "used"), JNum(s, "max"));
}

bool ReadFile(const epro::path_string& path, std::string& out) {
	FileStream f{ path, FileStream::in | FileStream::binary };
	if(f.fail())
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

void FillLocalReplays(irr::gui::IGUIComboBox* cb, std::vector<epro::path_string>& files, bool with_none, size_t max_bytes, bool edit = false) {
	cb->clear();
	files.clear();
	if(edit) { // due voci fisse davanti: file vuoto = nessun file da inviare
		cb->addItem(L"(non cambiare il replay)");
		cb->addItem(L"(togli il replay allegato)");
		files.emplace_back();
		files.emplace_back();
	}
	if(with_none) {
		cb->addItem(L"(nessun replay allegato)");
		files.emplace_back();
	}
	for(auto& file : Utils::FindFiles(Replay::GetReplayFolder(), { EPRO_TEXT("yrpx") })) {
		if(max_bytes) {
			std::string content;
			if(!ReadFile(Replay::GetReplayFilePath(file), content) || content.size() > max_bytes)
				continue; // oltre il tetto: non si offre nemmeno
		}
		files.push_back(Replay::GetReplayFilePath(file));
		cb->addItem(Utils::ToUnicodeIfNeeded(file).data());
	}
	if(cb->getItemCount())
		cb->setSelected(0);
}
}

void Game::BuildPlayerPanel() {
	// Icona utente viola in basso a destra: bottone senza bordo, sagoma disegnata
	// da MainLoop con due texture generate qui in memoria (nessun file da distribuire).
	for(int hover = 0; hover < 2; hover++) {
		constexpr int N = 64;
		auto* img = driver->createImage(irr::video::ECF_A8R8G8B8, irr::core::dimension2du(N, N));
		for(int y = 0; y < N; y++)
			for(int x = 0; x < N; x++) {
				// testa: cerchio; spalle: semiellisse; bordo sfumato di ~1.5px
				const float dh = std::sqrt(float((x - 32) * (x - 32) + (y - 20) * (y - 20))) - 13.f;
				const float ds = std::sqrt(float((x - 32) * (x - 32)) / (26.f * 26.f) + float((y - 60) * (y - 60)) / (22.f * 22.f)) * 22.f - 22.f;
				const float d = std::min(dh, y <= 60 ? ds : 99.f);
				const float a = std::clamp(0.5f - d / 1.5f, 0.f, 1.f);
				img->setPixel(x, y, hover ? irr::video::SColor(irr::u32(a * 255), 190, 150, 255) : irr::video::SColor(irr::u32(a * 255), 155, 107, 255));
			}
		texPlayerIcon[hover] = driver->addTexture(hover ? "player_icon_hover" : "player_icon", img);
		img->drop();
	}
	wBtnPlayer = env->addWindow(PlayerIconRect());
	wBtnPlayer->getCloseButton()->setVisible(false);
	wBtnPlayer->setDraggable(false);
	wBtnPlayer->setDrawTitlebar(false);
	wBtnPlayer->setDrawBackground(false);
	wBtnPlayer->setVisible(false);
	btnPlayerIcon = env->addButton(Scale(0, 0, 40, 40), wBtnPlayer, BUTTON_PLAYER_ICON, L"");
	btnPlayerIcon->setDrawBorder(false);
	btnPlayerIcon->setToolTipText(L"Profilo");

	wPlayer = env->addWindow(Scale(300, 50, 740, 560), false, L"Il mio profilo");
	wPlayer->getCloseButton()->setVisible(false);
	wPlayer->setVisible(false);
	stPlayerProfile = env->addStaticText(L"", Scale(20, 30, 420, 120), false, true, wPlayer);
	stPlayerSlots = env->addStaticText(L"", Scale(20, 122, 420, 162), false, true, wPlayer);
	lstPlayerPubs = env->addListBox(Scale(20, 168, 420, 340), wPlayer, -1, true);
	stPlayerStatus = env->addStaticText(L"", Scale(20, 346, 420, 396), false, true, wPlayer);
	env->addButton(Scale(20, 404, 150, 430), wPlayer, BUTTON_PLAYER_PUBDECK, L"Pubblica un deck");
	env->addButton(Scale(160, 404, 290, 430), wPlayer, BUTTON_PLAYER_CLOUD, L"I miei replay");
	env->addButton(Scale(300, 404, 420, 430), wPlayer, BUTTON_PLAYER_DELETE, L"Cancella");
	env->addButton(Scale(300, 440, 420, 466), wPlayer, BUTTON_PLAYER_EDIT, L"Modifica");
	env->addButton(Scale(20, 440, 140, 466), wPlayer, BUTTON_PLAYER_CLOUDDECKS, L"Mazzi nel cloud");
	env->addButton(Scale(150, 440, 290, 466), wPlayer, BUTTON_PLAYER_CLOSE, L"Chiudi");

	wPubDeck = env->addWindow(Scale(300, 60, 740, 540), false, L"Pubblica un deck");
	wPubDeck->getCloseButton()->setVisible(false);
	wPubDeck->setVisible(false);
	env->addStaticText(L"Mazzi locali (sola lettura):", Scale(20, 30, 420, 50), false, false, wPubDeck);
	cbPubDeckDeck = env->addComboBox(Scale(20, 54, 420, 79), wPubDeck, COMBOBOX_PUBDECK_DECK);
	cbPubDeckDeck->setMaxSelectionRows(10);
	lstPubDeckCards = env->addListBox(Scale(20, 84, 420, 214), wPubDeck, -1, true);
	env->addStaticText(L"Titolo", Scale(20, 222, 100, 242), false, false, wPubDeck);
	ebPubDeckTitle = env->addEditBox(L"", Scale(100, 220, 420, 245), true, wPubDeck);
	env->addStaticText(L"Descrizione", Scale(20, 252, 100, 272), false, false, wPubDeck);
	ebPubDeckDesc = env->addEditBox(L"", Scale(100, 250, 420, 275), true, wPubDeck);
	env->addStaticText(L"Replay", Scale(20, 282, 100, 302), false, false, wPubDeck);
	cbPubDeckReplay = env->addComboBox(Scale(100, 280, 420, 305), wPubDeck);
	stPubDeckStatus = env->addStaticText(L"", Scale(20, 314, 420, 400), false, true, wPubDeck);
	btnPubDeckSend = env->addButton(Scale(60, 410, 210, 435), wPubDeck, BUTTON_PUBDECK_SEND, L"Pubblica");
	env->addButton(Scale(230, 410, 380, 435), wPubDeck, BUTTON_PUBDECK_CLOSE, L"Chiudi");

	wCloudDecks = env->addWindow(Scale(300, 60, 740, 540), false, L"Mazzi nel cloud");
	wCloudDecks->getCloseButton()->setVisible(false);
	wCloudDecks->setVisible(false);
	lstCloudDecks = env->addListBox(Scale(20, 30, 420, 200), wCloudDecks, LISTBOX_CLOUDDECK_SLOT, true);
	env->addStaticText(L"Mazzo locale da caricare:", Scale(20, 208, 420, 228), false, false, wCloudDecks);
	cbCloudDeckLocal = env->addComboBox(Scale(20, 230, 420, 255), wCloudDecks);
	cbCloudDeckLocal->setMaxSelectionRows(10);
	btnCloudDeckPut = env->addButton(Scale(20, 264, 210, 290), wCloudDecks, BUTTON_CLOUDDECK_PUT, L"Carica");
	btnCloudDeckDelete = env->addButton(Scale(230, 264, 420, 290), wCloudDecks, BUTTON_CLOUDDECK_DELETE, L"Cancella");
	chkCloudDeckOnStart = env->addCheckBox(gGameConfig->cloudDecksOnStart, Scale(20, 300, 420, 322), wCloudDecks, CHECKBOX_CLOUDDECK_ONSTART, L"Aggiorna i mazzi dal cloud all'avvio");
	btnCloudDeckSync = env->addButton(Scale(20, 328, 210, 354), wCloudDecks, BUTTON_CLOUDDECK_SYNC, L"Scarica ora");
	stCloudDeckStatus = env->addStaticText(L"", Scale(20, 362, 420, 430), false, true, wCloudDecks);
	env->addButton(Scale(150, 438, 290, 462), wCloudDecks, BUTTON_CLOUDDECK_CLOSE, L"Chiudi");

	wLogout = env->addWindow(Scale(300, 120, 740, 400), false, L"Esci dall'account");
	wLogout->getCloseButton()->setVisible(false);
	wLogout->setVisible(false);
	stLogout = env->addStaticText(L"", Scale(20, 30, 420, 160), false, true, wLogout);
	btnLogout[0] = env->addButton(Scale(20, 170, 420, 196), wLogout, BUTTON_LOGOUT_1, L"");
	btnLogout[1] = env->addButton(Scale(20, 202, 420, 228), wLogout, BUTTON_LOGOUT_2, L"");
	btnLogout[2] = env->addButton(Scale(20, 234, 420, 260), wLogout, BUTTON_LOGOUT_3, L"Annulla");

	wCloud = env->addWindow(Scale(300, 60, 740, 540), false, L"I miei replay (cloud)");
	wCloud->getCloseButton()->setVisible(false);
	wCloud->setVisible(false);
	lstCloud = env->addListBox(Scale(20, 30, 420, 190), wCloud, -1, true);
	env->addStaticText(L"Carica sul cloud un replay di torneo salvato qui:", Scale(20, 196, 420, 216), false, false, wCloud);
	cbCloudLocal = env->addComboBox(Scale(20, 218, 420, 243), wCloud);
	env->addButton(Scale(20, 250, 200, 274), wCloud, BUTTON_CLOUD_UPLOAD, L"Carica sul cloud");
	env->addStaticText(L"Titolo", Scale(20, 286, 100, 306), false, false, wCloud);
	ebCloudTitle = env->addEditBox(L"", Scale(100, 284, 420, 309), true, wCloud);
	env->addStaticText(L"Descrizione", Scale(20, 316, 100, 336), false, false, wCloud);
	ebCloudDesc = env->addEditBox(L"", Scale(100, 314, 420, 339), true, wCloud);
	env->addButton(Scale(20, 346, 140, 370), wCloud, BUTTON_CLOUD_PUBLISH, L"Pubblica");
	env->addButton(Scale(150, 346, 300, 370), wCloud, BUTTON_CLOUD_UNPUBLISH, L"Ritira pubblicazione");
	env->addButton(Scale(310, 346, 420, 370), wCloud, BUTTON_CLOUD_DELETE, L"Cancella");
	stCloudStatus = env->addStaticText(L"", Scale(20, 378, 420, 430), false, true, wCloud);
	env->addButton(Scale(150, 438, 290, 462), wCloud, BUTTON_CLOUD_CLOSE, L"Chiudi");
}

void Game::QueuePlayerApi(std::string tag, std::string method, std::string path, std::string body) {
	player_api_queue.push_back({ std::move(tag), std::move(method), std::move(path), std::move(body) });
}

void Game::RequestPlayerProfile() {
	QueuePlayerApi("profile", "GET", "/v1/client/me/profile");
}

void Game::RefreshPublications() {
	QueuePlayerApi("pubs", "GET", "/v1/client/me/publications");
}

void Game::ClearPlayerProfile() {
	forced_nickname.clear();
	player_profile_requested = false;
	player_api_queue.clear();
	player_role.clear();
	judge_ticket.clear();
	ebNickName->setEnabled(true);
	ebNickNameOnline->setEnabled(true);
	for(auto* w : { wPlayer, wPubDeck, wCloud, wCloudDecks })
		if(w->isVisible())
			HideElement(w);
	if(!wMainMenu->isVisible())
		ShowElement(wMainMenu);
}

// Una volta a frame dal MainLoop (thread principale, gMutex preso dal chiamante dove serve).
void Game::PlayerPanelFrame() {
	const bool logged = !gGameConfig->titleCredential.empty() && gTitleCheckin;
	if(logged && !player_profile_requested) {
		player_profile_requested = true;
		RequestPlayerProfile();
		// FASE 122B: sincronizzazione all'apertura, dopo la richiesta del profilo (stessa credenziale, stessa coda).
		if(gGameConfig->cloudDecksOnStart)
			QueuePlayerApi("cloud_sync", "GET", "/v1/client/me/cloud-decks");
	}
	wBtnPlayer->setVisible(logged && wMainMenu->isVisible());
	UpdateCloudDeckButtons();
	LogoutFrame();
	SegnalaFrame(logged);
	if(!gTitleCheckin)
		return;
	TitleCheckin::ApiResult result;
	if(gTitleCheckin->TakeApiResult(result)) {
		if(result.tag == "deepdeck")
			FinishDeckFromLink(result);
		else if(result.tag.compare(0, 8, "segnala_") == 0)
			OnSegnalaApi(result);
		else
			OnPlayerApiResult(result);
	}
	if(!deck_link_id.empty() && !deck_link_started && !gTitleCheckin->ApiRequestRunning()) {
		// The id was validated by ParseDeckLink: it is 12 URL-safe chars.
		if(gTitleCheckin->StartPublicGet("deepdeck", "/v1/public/decks/" + deck_link_id + "/ydk"))
			deck_link_started = true;
		else {
			deck_link_id.clear();
			PopupMessage(L"Mazzo non trovato o non raggiungibile.");
		}
	}
	// FASE 124d: la scheda Judge Chat serve solo dove il contratto lo vuole; ritiro periodico del biglietto.
	JudgeChatFrame(JudgeButtonVisible(logged, (dInfo.isInDuel || dInfo.isReplay) && !dInfo.isSingleMode));
	if(!judge_ticket.empty() && NowMs() >= judge_next_poll_ms && player_api_queue.empty() && !gTitleCheckin->ApiRequestRunning()) {
		judge_next_poll_ms = NowMs() + 3000;
		QueuePlayerApi("judge_poll", "GET", "/v1/client/judge/questions/" + judge_ticket);
	}
	if(!player_api_queue.empty() && !gTitleCheckin->ApiRequestRunning()) {
		auto call = std::move(player_api_queue.front());
		player_api_queue.pop_front();
		if(!gTitleCheckin->StartApiRequest(call.tag, call.method, call.path, call.body)) {
			TitleCheckin::ApiResult failed;
			failed.tag = call.tag;
			OnPlayerApiResult(failed);
		}
	}
}

void Game::OpenDeckFromLink(const std::string& id) {
	deck_link_id = id;
	deck_link_started = false;
}

void Game::FinishDeckFromLink(const TitleCheckin::ApiResult& r) {
	deck_link_id.clear();
	deck_link_started = false;
	const auto fail = [&] { PopupMessage(L"Mazzo non trovato o non raggiungibile."); };
	if(!r.transport_ok || r.status_code != 200 || r.body.empty())
		return fail();
	deck_link_name = ygo::deep_link::SafeDeckFileName(ygo::deep_link::DeckNameFromDisposition(r.disposition));
	deck_link_body = r.body;
	// A link must not write into the deck folder on its own: ask first.
	menuHandler.prev_operation = ACTION_CONFIRM_DECK_LINK;
	stQMessage->setText(epro::format(L"Un link vuole salvare il mazzo \"{}\" nella tua cartella dei mazzi e aprirlo nell'editor. Vuoi continuare?", Utils::ToUnicodeIfNeeded(deck_link_name)).data());
	SetCentered(wQuery);
	PopupElement(wQuery);
}

void Game::ConfirmDeckFromLink(bool yes) {
	const auto name = std::move(deck_link_name);
	const auto body = std::move(deck_link_body);
	deck_link_name.clear();
	deck_link_body.clear();
	if(!yes)
		return;
	const auto fail = [&] { PopupMessage(L"Mazzo non trovato o non raggiungibile."); };
	const auto folder = epro::path_string(DeckManager::GetDeckFolder());
	const auto path_of = [&](const std::string& stem) { return folder + EPRO_TEXT("/") + Utils::ToPathString(stem) + EPRO_TEXT(".ydk"); };
	const auto stem = ygo::deep_link::FirstFreeDeckStem(name, [&](const std::string& s) { return Utils::FileExists(path_of(s)); });
	if(stem.empty()) {
		PopupMessage(L"Nella cartella dei mazzi non c'e' un nome libero per questo mazzo: rinomina o elimina qualche mazzo e riprova.");
		return;
	}
	const auto path = path_of(stem);
	{
		FileStream f{ path, FileStream::out | FileStream::binary | FileStream::trunc };
		if(f.fail())
			return fail();
		f.write(body.data(), body.size());
		if(f.fail())
			return fail();
	}
	// Same sequence as BUTTON_DECK_EDIT with a dropped .ydk (menu_handler.cpp).
	if(!wMainMenu->isVisible() || !deckBuilder.SetCurrentDeckFromFile(path, true))
		return fail();
	RefreshDeck(cbDBDecks);
	ebDeckname->setText(Utils::ToUnicodeIfNeeded(Utils::GetFileName(path)).data());
	cbDBDecks->setSelected(-1);
	HideElement(wMainMenu);
	deckBuilder.Initialize();
}

void Game::OnPlayerApiResult(const TitleCheckin::ApiResult& r) {
	const auto j = nlohmann::json::parse(r.body, nullptr, false);
	auto say = [&](irr::gui::IGUIStaticText* st, const std::wstring& text) { st->setText(text.data()); };
	const auto& tag = r.tag;
	if(tag == "profile") {
		if(!Ok(r) || !j.is_object())
			return; // all'avvio niente rumore: il nickname resta quello locale
		const auto nick = JStr(j, "nickname");
		player_role = JStr(j, "role");
		const auto& rank = j.contains("rank") ? j["rank"] : nlohmann::json();
		const auto& xp = j.contains("experience") ? j["experience"] : nlohmann::json();
		std::wstring rank_text = W(JStr(rank, "grade"));
		if(rank.is_object() && rank.contains("league") && rank["league"].is_number())
			rank_text += epro::format(L" (lega {})", JNum(rank, "league"));
		std::wstring text = epro::format(L"Nickname: {}\nRuolo: {}\nRango: {}\nEsperienza: livello {} - {} ({}%)",
			W(nick), W(JStr(j, "role")), rank_text, JNum(xp, "level"), W(JStr(xp, "title")),
			static_cast<long long>(xp.is_object() && xp.contains("fraction") && xp["fraction"].is_number() ? xp["fraction"].get<double>() * 100.0 : 0.0));
		stPlayerProfile->setText(text.data());
		if(!nick.empty()) {
			// Nickname forzato: quello della piattaforma, non modificabile.
			forced_nickname = nick;
			const auto wnick = W(nick);
			ebNickName->setText(wnick.data());
			ebNickNameOnline->setText(wnick.data());
			ebNickName->setEnabled(false);
			ebNickNameOnline->setEnabled(false);
		}
		return;
	}
	if(tag.compare(0, 6, "judge_") == 0) {
		OnJudgeChatApi(r);
		return;
	}
	if(tag == "pubs") {
		if(!Ok(r) || !j.is_object()) {
			say(stPlayerStatus, GENERIC_ERROR);
			return;
		}
		lstPlayerPubs->clear();
		player_pubs.clear();
		cloud_ids.clear();
		cloud_published.clear();
		lstCloud->clear();
		if(j.contains("decks") && j["decks"].is_array()) {
			for(const auto& d : j["decks"]) {
				auto name = JStr(d, "name");
				if(name.empty()) name = JStr(d, "title");
				lstPlayerPubs->addItem(epro::format(L"[Mazzo] {}", W(name)).data());
				player_pubs.push_back({ true, JStr(d, "id"), true, name, JStr(d, "description") });
			}
		}
		if(j.contains("replays") && j["replays"].is_array()) {
			for(const auto& c : j["replays"]) {
				const bool published = c.contains("published") && c["published"].is_object();
				const auto line = epro::format(L"{}{}", W(JStr(c, "name")),
					published ? epro::format(L"  [pubblicato, {} visite]", JNum(c["published"], "views")) : std::wstring{});
				lstPlayerPubs->addItem(epro::format(L"[Replay] {}", line).data());
				player_pubs.push_back({ false, JStr(c, "id"), published });
				lstCloud->addItem(line.data());
				cloud_ids.push_back(JStr(c, "id"));
				cloud_published.push_back(published);
			}
		}
		const auto& slots = j.contains("slots") ? j["slots"] : nlohmann::json();
		stPlayerSlots->setText(epro::format(L"{}   {}   {}", Slot(slots, "decks", L"Mazzi"), Slot(slots, "cloud", L"Replay cloud"), Slot(slots, "published", L"Replay pubblicati")).data());
		return;
	}
	if(tag == "cloud_list" || tag == "cloud_sync" || tag == "cloud_sync_manual") {
		const bool manual = tag == "cloud_sync_manual";
		if(!Ok(r) || !j.is_array()) {
			if(tag != "cloud_sync") // all'avvio un fallimento di rete non fa rumore
				say(stCloudDeckStatus, GENERIC_ERROR);
			return;
		}
		for(auto& c : cloud_slots)
			c = CloudSlot{};
		for(const auto& d : j) {
			const auto n = JNum(d, "slot");
			if(n >= 1 && n <= 10)
				cloud_slots[n - 1] = { true, JStr(d, "name"), JStr(d, "updated_at") };
		}
		FillCloudDeckList();
		if(tag != "cloud_list")
			ApplyCloudDecks(r.body, manual);
		return;
	}
	if(tag == "logout_check") {
		if(logout_state != LOGOUT_CHECK)
			return;
		const auto who = LogoutAccount(forced_nickname);
		if(!Ok(r) || !j.is_array())
			return LogoutShow(LOGOUT_OFFLINE, epro::format(L"Non riesco a raggiungere il server: non posso controllare né caricare i mazzi del cloud di {}. Se esci, i file «[Cloud] …» restano su questo PC.", who),
				L"Lascia i mazzi ed esci", nullptr, L"Annulla");
		std::vector<CloudLocalDeck> local;
		for(const auto& d : logout_decks)
			local.push_back({ d.stem, d.content });
		std::vector<CloudRemoteDeck> remote;
		for(const auto& d : j) {
			const auto n = JNum(d, "slot");
			if(n >= 1 && n <= 10)
				remote.push_back({ static_cast<int>(n), JStr(d, "name"), JStr(d, "ydk") });
		}
		const auto plan = PlanCloudLogout(local, remote);
		std::wstring names;
		int modified = 0;
		for(size_t i = 0; i < plan.size(); ++i) {
			logout_decks[i].modified = plan[i].modified;
			logout_decks[i].slot = plan[i].slot;
			if(!plan[i].modified)
				continue;
			if(++modified <= 6)
				names += (names.empty() ? L"" : L", ") + W(logout_decks[i].name);
		}
		if(modified > 6)
			names += epro::format(L" e altri {}", modified - 6);
		if(!modified) {
			const auto n = LogoutDeleteFiles(false);
			return FinishLogout(epro::format(L"Tolti da questo PC {} mazzi del cloud (la copia nel cloud resta).", n));
		}
		return LogoutShow(LOGOUT_QUESTION, epro::format(L"Su questo PC ci sono {} mazzi del cloud di {} modificati e non ancora caricati: {}.", modified, who, names),
			L"Carica le modifiche ed esci", L"Esci senza caricare", L"Annulla");
	}
	if(tag == "logout_put") {
		if(logout_state != LOGOUT_UPLOAD || !logout_inflight)
			return;
		logout_inflight = false;
		auto& d = logout_decks[logout_pos];
		if(Ok(r)) {
			logout_next_ms = NowMs() + 3000;
			logout_pos++;
			return;
		}
		const auto err = r.transport_ok ? nlohmann::json::parse(r.body, nullptr, false) : nlohmann::json();
		if(r.status_code == 429) { // si ritenta lo stesso mazzo
			logout_next_ms = NowMs() + std::clamp(JNum(err, "retry_after_s"), 1LL, 60LL) * 1000;
			return;
		}
		d.failed = true;
		d.reason = r.status_code == 409 ? "nome già usato da un altro slot" : r.status_code == 400 ? "mazzo non valido" : "il server non risponde";
		logout_pos++;
		return;
	}
	if(tag == "cloud_put" || tag == "cloud_del") {
		if(Ok(r)) {
			cloud_wait_until_ms = NowMs() + 3000;
			say(stCloudDeckStatus, tag == "cloud_put" ? L"Mazzo salvato nel cloud." : L"Slot svuotato.");
			QueuePlayerApi("cloud_list", "GET", "/v1/client/me/cloud-decks");
			return;
		}
		const auto err = r.transport_ok ? nlohmann::json::parse(r.body, nullptr, false) : nlohmann::json();
		if(r.status_code == 429) {
			const auto secs = std::clamp(JNum(err, "retry_after_s"), 1LL, 60LL);
			cloud_wait_until_ms = NowMs() + secs * 1000;
			say(stCloudDeckStatus, epro::format(L"Aspetta ancora {} secondi e riprova.", secs));
		} else if(r.status_code == 409) {
			say(stCloudDeckStatus, L"Hai già un altro slot con questo nome.");
		} else if(r.status_code == 400) {
			say(stCloudDeckStatus, L"Questo mazzo non si può caricare: controlla nome e contenuto.");
		} else {
			say(stCloudDeckStatus, GENERIC_ERROR);
		}
		return;
	}
	// Azioni: esito in una frase, poi si rilegge l'elenco.
	struct Action { const char* tag; const wchar_t* done; irr::gui::IGUIStaticText* st; };
	const Action actions[] = {
		{ "deck_publish", L"Mazzo pubblicato.", stPubDeckStatus },
		{ "deck_edit", L"Mazzo modificato.", stPubDeckStatus },
		{ "deck_delete", L"Mazzo cancellato.", stPlayerStatus },
		{ "replay_upload", L"Replay caricato sul cloud.", stCloudStatus },
		{ "replay_publish", L"Replay pubblicato.", stCloudStatus },
		{ "replay_unpublish", L"Pubblicazione ritirata.", stCloudStatus },
		{ "replay_delete", L"Replay cancellato.", stCloudStatus },
	};
	for(const auto& a : actions) {
		if(tag != a.tag)
			continue;
		if(!Ok(r)) {
			say(a.st, ErrorText(r));
			return;
		}
		std::wstring text = a.done;
		if(tag == "replay_publish" && !JStr(j, "publicId").empty())
			text += epro::format(L" Codice: {}", W(JStr(j, "publicId")));
		say(a.st, text);
		if(tag == "deck_publish") {
			ebPubDeckTitle->setText(L"");
			ebPubDeckDesc->setText(L"");
		}
		RefreshPublications();
	}
}

void Game::FillCloudDeckList() {
	const auto sel = lstCloudDecks->getSelected();
	lstCloudDecks->clear();
	for(int i = 0; i < 10; i++) {
		const auto& c = cloud_slots[i];
		std::string when = c.updated_at.substr(0, 16);
		std::replace(when.begin(), when.end(), 'T', ' ');
		lstCloudDecks->addItem(c.used ? epro::format(L"{}. {}  ({})", i + 1, W(c.name), W(when)).data() : epro::format(L"{}. (vuoto)", i + 1).data());
	}
	lstCloudDecks->setSelected(sel >= 0 ? sel : 0);
	cloud_delete_confirming = false;
	UpdateCloudDeckButtons();
}

// Ogni frame: i testi dei pulsanti seguono lo slot scelto e il conto alla rovescia.
void Game::UpdateCloudDeckButtons() {
	if(!wCloudDecks->isVisible())
		return;
	const auto sel = lstCloudDecks->getSelected();
	const bool used = sel >= 0 && sel < 10 && cloud_slots[sel].used;
	const long long left_ms = cloud_wait_until_ms - NowMs();
	const int secs = left_ms > 0 ? static_cast<int>((left_ms + 999) / 1000) : 0;
	const int state = secs * 4 + (used ? 1 : 0) + (cloud_delete_confirming ? 2 : 0);
	if(state == cloud_wait_shown)
		return;
	cloud_wait_shown = state;
	const std::wstring wait = secs ? epro::format(L" ({} s)", secs) : std::wstring{};
	btnCloudDeckPut->setText(((used ? L"Sostituisci" : L"Carica") + wait).data());
	btnCloudDeckDelete->setText(((cloud_delete_confirming ? L"Conferma cancellazione" : L"Cancella") + wait).data());
	btnCloudDeckPut->setEnabled(!secs);
	btnCloudDeckDelete->setEnabled(!secs && used);
}

// Logout: prima dei file [Cloud] locali (deck/ radice) si decide cosa farne; FinishLogout e' il vecchio logout, invariato.
void Game::FinishLogout(const std::wstring& nota) {
	logout_state = LOGOUT_NONE;
	logout_inflight = false;
	if(wLogout->isVisible())
		HideElement(wLogout);
	// Logout is instant, no confirmation window: symmetric
	// with how casually a credential is entered — nothing
	// destructive happens on this client's side beyond the
	// D104 binding, which ClearForLogout() resets right
	// here.
	//
	// FASE 27.2-bis: le due righe sotto il clear non sono
	// rifinitura. Prima il logout cancellava davvero ma non
	// diceva niente (solo l'etichetta che passava a Login) e
	// **non svuotava la casella**: riaprendo Login ci si
	// ritrovava dentro la chiave vecchia — cioe' proprio
	// quella sbagliata — pronta da risalvare. E' la cosa che
	// il 2026-09-25 ha fatto sembrare il logout rotto, e che
	// smentiva il commento che stava qui ("can always log
	// back in immediately"): vero sul modello, falso sullo
	// schermo, perche' il campo ripopolato rimandava dritto
	// all'errore.
	gGameConfig->titleCredential.clear();
	SaveConfig();
	if(gTitleStore)
		gTitleStore->ClearForLogout();
	UpdateTitleAuthButton();
	// dalla finestra di logout il menu e' nascosto: ClearPlayerProfile lo rimostrerebbe con una dissolvenza che corre insieme a quella di HideElement qui sotto
	if(!wMainMenu->isVisible())
		wMainMenu->setVisible(true);
	ClearPlayerProfile();
	ebTitleCredential->setText(L"");
	// FASE 133: niente piu' wMessage qui. Il giro dopo, il prompt
	// automatico di MainLoop (chiave vuota + menu visibile) apriva
	// wTitleAuth SOPRA il messaggio ancora aperto, e finche' wMessage
	// e' visibile OnEvent scarta ogni clic tranne il suo OK: Salva
	// non faceva niente. Si va dritti alla finestra della chiave e la
	// frase sta dentro di lei.
	std::wstring text = L"Disconnesso: la chiave è stata cancellata da questo client.\n"
						L"La point list personalizzata resta caricata fino alla chiusura del gioco.";
	if(!nota.empty())
		text += L"\n" + nota;
	stTitleAuthStatus->setText(text.data());
	title_auth_prompted = true;
	HideElement(wMainMenu);
	ShowElement(wTitleAuth);
}

void Game::StartLogout() {
	logout_decks.clear();
	const auto folder = epro::path_string(DeckManager::GetDeckFolder());
	for(auto& file : Utils::FindFiles(DeckManager::GetDeckFolder(), { EPRO_TEXT("ydk") })) {
		file.erase(file.size() - 4);
		LogoutDeck d;
		d.stem = Utils::ToUTF8IfNeeded(file);
		// solo radice e prefisso "[Cloud] ": gli altri mazzi non si toccano mai
		if(d.stem.find_first_of("/\\") != std::string::npos || CloudDeckSlotName(d.stem) == d.stem)
			continue;
		d.name = CloudDeckSlotName(d.stem);
		ReadFile(folder + EPRO_TEXT("/") + file + EPRO_TEXT(".ydk"), d.content);
		logout_decks.push_back(std::move(d));
	}
	if(logout_decks.empty())
		return FinishLogout(L"");
	HideElement(wMainMenu);
	LogoutShow(LOGOUT_CHECK, epro::format(L"Controllo i mazzi del cloud di {}…", LogoutAccount(forced_nickname)), nullptr, nullptr, L"Annulla");
	QueuePlayerApi("logout_check", "GET", "/v1/client/me/cloud-decks");
}

void Game::LogoutShow(int state, const std::wstring& text, const wchar_t* l1, const wchar_t* l2, const wchar_t* l3) {
	logout_state = state;
	logout_shown = -1;
	stLogout->setText(text.data());
	const wchar_t* labels[3] = { l1, l2, l3 };
	for(int i = 0; i < 3; ++i) {
		btnLogout[i]->setVisible(labels[i] != nullptr);
		if(labels[i])
			btnLogout[i]->setText(labels[i]);
	}
	if(!wLogout->isVisible())
		ShowElement(wLogout);
}

// Cancella solo file [Cloud] della radice, scelti da StartLogout; i falliti si possono tenere.
int Game::LogoutDeleteFiles(bool keep_failed) {
	int n = 0;
	for(const auto& d : logout_decks) {
		if(keep_failed && d.failed)
			continue;
		if(Utils::FileDelete(epro::path_string(DeckManager::GetDeckFolder()) + EPRO_TEXT("/") + Utils::ToPathString(d.stem) + EPRO_TEXT(".ydk")))
			n++;
	}
	RefreshDeck(cbDBDecks);
	return n;
}

std::wstring Game::LogoutFailedText() {
	std::wstring list;
	for(const auto& d : logout_decks)
		if(d.failed)
			list += (list.empty() ? L"" : L", ") + epro::format(L"{} ({})", W(d.name), W(d.reason));
	return list;
}

void Game::LogoutButton(int id) {
	if(id == BUTTON_LOGOUT_3) { // Annulla: in ogni stato, senza cancellare niente; un'eventuale risposta in volo viene ignorata
		logout_state = LOGOUT_NONE;
		logout_inflight = false;
		player_api_queue.erase(std::remove_if(player_api_queue.begin(), player_api_queue.end(), [](const auto& c) { return c.tag.compare(0, 7, "logout_") == 0; }), player_api_queue.end());
		HideElement(wLogout);
		ShowElement(wMainMenu);
	} else if(logout_state == LOGOUT_OFFLINE && id == BUTTON_LOGOUT_1) {
		FinishLogout(L"I mazzi del cloud sono rimasti su questo PC: il server non rispondeva.");
	} else if(logout_state == LOGOUT_QUESTION && id == BUTTON_LOGOUT_1) {
		logout_pos = 0;
		logout_next_ms = 0;
		LogoutShow(LOGOUT_UPLOAD, L"", nullptr, nullptr, L"Annulla");
	} else if(logout_state == LOGOUT_QUESTION && id == BUTTON_LOGOUT_2) {
		FinishLogout(epro::format(L"Tolti da questo PC {} mazzi del cloud; le modifiche non caricate sono perse.", LogoutDeleteFiles(false)));
	} else if(logout_state == LOGOUT_FAILED && id == BUTTON_LOGOUT_1) {
		const auto left = LogoutFailedText();
		LogoutDeleteFiles(true);
		FinishLogout(L"Rimasti su questo PC: " + left + L".");
	}
}

// Una volta a frame (PlayerPanelFrame): un PUT alla volta, con la pausa che il server pretende fra due scritture.
void Game::LogoutFrame() {
	if(logout_state != LOGOUT_UPLOAD)
		return;
	const auto now = NowMs();
	while(logout_pos < logout_decks.size() && !logout_decks[logout_pos].modified)
		logout_pos++;
	if(logout_pos >= logout_decks.size()) {
		int ok = 0, failed = 0;
		for(const auto& d : logout_decks) {
			failed += d.failed;
			ok += d.modified && !d.failed;
		}
		if(!failed) {
			LogoutDeleteFiles(false);
			return FinishLogout(epro::format(L"Caricati {} mazzi nel cloud e tolti da questo PC.", ok));
		}
		return LogoutShow(LOGOUT_FAILED, epro::format(L"Caricati {} mazzi. Non caricati: {}. Se esci restano su questo PC.", ok, LogoutFailedText()), L"Lascia questi ed esci", nullptr, L"Annulla");
	}
	// testo di attesa: solo scenico
	static const wchar_t* const fake[] = { L"Contatto il server…", L"Impacchetto il mazzo…", L"Conto le carte…", L"Mescolo per sicurezza…",
		L"Lucido le foil…", L"Controllo che non manchi niente…", L"Chiedo il permesso all'Oracolo…", L"Spedisco…" };
	const int key = static_cast<int>(logout_pos) * 8 + static_cast<int>(now / 1000 % 8);
	if(key != logout_shown) {
		logout_shown = key;
		int i = 0, total = 0;
		for(size_t k = 0; k < logout_decks.size(); ++k)
			if(logout_decks[k].modified) {
				total++;
				if(k <= logout_pos)
					i++;
			}
		stLogout->setText(epro::format(L"Mazzo {} di {}: {}\n{}", i, total, W(logout_decks[logout_pos].name), fake[now / 1000 % 8]).data());
	}
	if(logout_inflight || now < logout_next_ms)
		return;
	auto& d = logout_decks[logout_pos];
	if(d.slot == 0) {
		d.failed = true;
		d.reason = "nessuno slot libero";
		logout_pos++;
		return;
	}
	logout_inflight = true;
	QueuePlayerApi("logout_put", "PUT", "/v1/client/cloud-decks/" + std::to_string(d.slot), nlohmann::json{ { "name", d.name }, { "ydk", d.content } }.dump());
}

// Regola 3 della forma (cloud-mazzi.md): lo scaricamento non cancella mai file locali (il logout si, StartLogout: decisione dell'utente 2026-12-24); i file stanno nella radice di deck/ come "[Cloud] <slot>.ydk".
void Game::ApplyCloudDecks(const std::string& body, bool manual) {
	const auto j = nlohmann::json::parse(body, nullptr, false);
	if(!j.is_array())
		return;
	const auto folder = epro::path_string(DeckManager::GetDeckFolder());
	int downloaded = 0, kept = 0, same = 0, failed = 0;
	for(const auto& d : j) {
		const auto name = JStr(d, "name");
		const auto cloud_time = ParseCloudTimestamp(JStr(d, "updated_at"));
		if(!d.contains("ydk") || !d["ydk"].is_string() || cloud_time < 0 || !CloudDeckNameIsSafeFileName(name)) {
			failed++;
			continue;
		}
		const auto ydk = d["ydk"].get<std::string>();
		const auto path = folder + EPRO_TEXT("/") + Utils::ToPathString(CloudDeckFileName(name)) + EPRO_TEXT(".ydk");
		long long mtime = 0;
		std::string current;
		const bool exists = LocalMtime(path, mtime) && ReadFile(path, current);
		switch(DecideCloudDeck(exists, mtime, cloud_time, exists && current == ydk)) {
		case CloudDeckAction::Skip: same++; continue;
		case CloudDeckAction::KeepLocal: kept++; continue;
		case CloudDeckAction::Download: break;
		}
		// Scrittura atomica: .tmp (estensione non .ydk, quindi mai in lista) poi rename sopra il definitivo.
		const auto tmp = path + EPRO_TEXT(".tmp");
		bool ok = false;
		{
			FileStream f{ tmp, FileStream::out | FileStream::binary | FileStream::trunc };
			if(!f.fail()) {
				f.write(ydk.data(), ydk.size());
				f.flush();
				ok = !f.fail();
			}
		}
		if(ok) {
			SetLocalMtime(tmp, cloud_time);
#if defined(_WIN32)
			ok = ::MoveFileExW(tmp.data(), path.data(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
			ok = rename(tmp.data(), path.data()) == 0;
#endif
		}
		if(!ok) {
			Utils::FileDelete(tmp);
			failed++;
			continue;
		}
		downloaded++;
	}
	ErrorLog("Cloud decks: {} scaricati, {} locali piu' recenti, {} uguali, {} non applicati.", downloaded, kept, same, failed);
	if(downloaded)
		RefreshDeck(cbDBDecks);
	if(manual)
		stCloudDeckStatus->setText(epro::format(L"Scaricati {} mazzi in deck/ come \"[Cloud] ...\" ({} già aggiornati o più recenti qui).", downloaded, same + kept).data());
}

void Game::OnPubDeckDeckChanged() {
	lstPubDeckCards->clear();
	pubdeck_ydk.clear();
	const auto sel = cbPubDeckDeck->getSelected();
	if(sel < 0)
		return;
	Deck deck;
	if(!DeckManager::LoadDeckFromFile(Utils::ToPathString(cbPubDeckDeck->getItem(sel)), deck, true)) {
		stPubDeckStatus->setText(L"Impossibile leggere questo mazzo.");
		return;
	}
	stPubDeckStatus->setText(L"");
	const auto names = DeckManager::ExportDeckCardNames(deck);
	size_t pos = 0;
	while(pos < names.size()) {
		auto end = names.find(L'\n', pos);
		if(end == std::wstring::npos)
			end = names.size();
		lstPubDeckCards->addItem(names.substr(pos, end - pos).data());
		pos = end + 1;
	}
	auto section = [this](const char* header, const Deck::Vector& cards) {
		pubdeck_ydk += header;
		for(auto card : cards)
			pubdeck_ydk += epro::to_string(card->getRealCode()) + "\n";
	};
	section("#main\n", deck.main);
	section("#extra\n", deck.extra);
	section("!side\n", deck.side);
	if(ebPubDeckTitle->getText()[0] == 0)
		ebPubDeckTitle->setText(cbPubDeckDeck->getItem(sel));
}

// Replay da mandare al bot: in un replay il file aperto (gia' oscurato), in una partita lo stato visto finora.
bool Game::CollectJudgeReplay(std::string& out) {
	if(dInfo.isReplay) {
		const auto name = ReplayMode::cur_replay.GetReplayName();
		if(name.empty() || (!ReadFile(name, out) && !ReadFile(Replay::GetReplayFilePath(name), out)))
			return false;
	} else {
		std::vector<uint8_t> blob;
		if(!DuelClient::BuildJudgeSnapshot(blob))
			return false;
		out.assign(blob.begin(), blob.end());
	}
	return !out.empty() && out.size() <= 512u * 1024u; // stesso tetto del bot (MAX_YRPX_BYTES)
}

void Game::OnPlayerPanelButton(int id) {
	auto selected_cloud = [this]() -> int {
		const auto sel = lstCloud->getSelected();
		return (sel >= 0 && static_cast<size_t>(sel) < cloud_ids.size()) ? sel : -1;
	};
	switch(id) {
	case BUTTON_PLAYER_ICON:
		if(wPlayer->isVisible())
			break;
		stPlayerStatus->setText(L"");
		RequestPlayerProfile();
		RefreshPublications();
		HideElement(wMainMenu);
		ShowElement(wPlayer);
		break;
	case BUTTON_PLAYER_CLOSE:
		HideElement(wPlayer);
		ShowElement(wMainMenu);
		break;
	case BUTTON_PLAYER_PUBDECK:
		pubdeck_edit_id.clear();
		wPubDeck->setText(L"Pubblica un deck");
		cbPubDeckDeck->setVisible(true);
		lstPubDeckCards->setVisible(true);
		btnPubDeckSend->setText(L"Pubblica");
		stPubDeckStatus->setText(L"");
		RefreshDeck(cbPubDeckDeck);
		FillLocalReplays(cbPubDeckReplay, pubdeck_replay_files, true, MAX_ATTACHED_REPLAY);
		ebPubDeckTitle->setText(L"");
		ebPubDeckDesc->setText(L"");
		OnPubDeckDeckChanged();
		HideElement(wPlayer);
		ShowElement(wPubDeck);
		break;
	case BUTTON_PLAYER_EDIT: {
		const auto sel = lstPlayerPubs->getSelected();
		if(sel < 0 || static_cast<size_t>(sel) >= player_pubs.size() || !player_pubs[sel].is_deck || player_pubs[sel].id.empty()) {
			stPlayerStatus->setText(L"Seleziona prima un mazzo pubblicato dall'elenco.");
			break;
		}
		pubdeck_edit_id = player_pubs[sel].id;
		wPubDeck->setText(L"Modifica pubblicazione");
		cbPubDeckDeck->setVisible(false); // le carte non si modificano: per cambiarle si ripubblica
		lstPubDeckCards->setVisible(false);
		btnPubDeckSend->setText(L"Salva");
		FillLocalReplays(cbPubDeckReplay, pubdeck_replay_files, false, MAX_ATTACHED_REPLAY, true);
		ebPubDeckTitle->setText(W(player_pubs[sel].name).data());
		ebPubDeckDesc->setText(W(player_pubs[sel].description).data());
		stPubDeckStatus->setText(L"Descrizione vuota = la cancella. Le carte non si modificano.");
		HideElement(wPlayer);
		ShowElement(wPubDeck);
		break;
	}
	case BUTTON_PUBDECK_CLOSE:
		HideElement(wPubDeck);
		ShowElement(wPlayer);
		break;
	case BUTTON_PUBDECK_SEND: {
		if(!pubdeck_edit_id.empty()) {
			nlohmann::json body = nlohmann::json::object();
			const std::string title = Utils::ToUTF8IfNeeded(std::wstring(ebPubDeckTitle->getText()));
			const std::string desc = Utils::ToUTF8IfNeeded(std::wstring(ebPubDeckDesc->getText()));
			if(!title.empty()) body["name"] = title;
			body["description"] = desc; // 98N: campo precompilato, vuoto = svuota
			const auto rsel = cbPubDeckReplay->getSelected();
			if(rsel == static_cast<int>(EDIT_REMOVE)) {
				body["replay"] = nullptr;
			} else if(rsel > static_cast<int>(EDIT_REMOVE) && static_cast<size_t>(rsel) < pubdeck_replay_files.size()) {
				std::string content;
				if(!ReadFile(pubdeck_replay_files[rsel], content) || content.empty() || content.size() > MAX_ATTACHED_REPLAY) {
					stPubDeckStatus->setText(L"Il replay allegato supera 64 KB o non si legge.");
					break;
				}
				body["replay"] = base64_encode<std::string>(content);
			}
			stPubDeckStatus->setText(L"Invio in corso...");
			QueuePlayerApi("deck_edit", "PUT", "/v1/client/decks/" + pubdeck_edit_id, body.dump());
			break;
		}
		const std::string title = Utils::ToUTF8IfNeeded(std::wstring(ebPubDeckTitle->getText()));
		if(pubdeck_ydk.empty() || title.empty()) {
			stPubDeckStatus->setText(L"Scegli un mazzo e scrivi un titolo.");
			break;
		}
		nlohmann::json body{ { "name", title }, { "description", Utils::ToUTF8IfNeeded(std::wstring(ebPubDeckDesc->getText())) }, { "ydk", pubdeck_ydk } };
		const auto rsel = cbPubDeckReplay->getSelected();
		if(rsel > 0 && static_cast<size_t>(rsel) < pubdeck_replay_files.size()) {
			std::string content;
			if(!ReadFile(pubdeck_replay_files[rsel], content) || content.empty() || content.size() > MAX_ATTACHED_REPLAY) {
				stPubDeckStatus->setText(L"Il replay allegato supera 64 KB o non si legge.");
				break;
			}
			body["replay"] = base64_encode<std::string>(content);
		}
		stPubDeckStatus->setText(L"Invio in corso...");
		QueuePlayerApi("deck_publish", "POST", "/v1/client/decks", body.dump());
		break;
	}
	case BUTTON_PLAYER_DELETE: {
		const auto sel = lstPlayerPubs->getSelected();
		if(sel < 0 || static_cast<size_t>(sel) >= player_pubs.size()) {
			stPlayerStatus->setText(L"Seleziona prima una pubblicazione dall'elenco.");
			break;
		}
		const auto& pub = player_pubs[sel];
		if(pub.id.empty()) {
			stPlayerStatus->setText(GENERIC_ERROR);
			break;
		}
		stPlayerStatus->setText(L"Cancellazione in corso...");
		QueuePlayerApi(pub.is_deck ? "deck_delete" : "replay_delete", "DELETE", (pub.is_deck ? "/v1/client/decks/" : "/v1/client/replays/") + pub.id);
		break;
	}
	case BUTTON_PLAYER_CLOUD:
		stCloudStatus->setText(L"");
		FillLocalReplays(cbCloudLocal, cloud_local_files, false, 0);
		RefreshPublications();
		HideElement(wPlayer);
		ShowElement(wCloud);
		break;
	case BUTTON_PLAYER_CLOUDDECKS:
		stCloudDeckStatus->setText(L"");
		cloud_delete_confirming = false;
		cloud_wait_shown = -1;
		chkCloudDeckOnStart->setChecked(gGameConfig->cloudDecksOnStart);
		RefreshDeck(cbCloudDeckLocal);
		FillCloudDeckList();
		QueuePlayerApi("cloud_list", "GET", "/v1/client/me/cloud-decks");
		HideElement(wPlayer);
		ShowElement(wCloudDecks);
		break;
	case BUTTON_LOGOUT_1:
	case BUTTON_LOGOUT_2:
	case BUTTON_LOGOUT_3:
		LogoutButton(id);
		break;
	case BUTTON_CLOUDDECK_CLOSE:
		HideElement(wCloudDecks);
		ShowElement(wPlayer);
		break;
	case CHECKBOX_CLOUDDECK_ONSTART:
		gGameConfig->cloudDecksOnStart = chkCloudDeckOnStart->isChecked();
		SaveConfig();
		break;
	case BUTTON_CLOUDDECK_SYNC:
		stCloudDeckStatus->setText(L"Scarico...");
		QueuePlayerApi("cloud_sync_manual", "GET", "/v1/client/me/cloud-decks");
		break;
	case BUTTON_CLOUDDECK_PUT: {
		const auto slot = lstCloudDecks->getSelected();
		const auto dsel = cbCloudDeckLocal->getSelected();
		if(slot < 0 || slot >= 10 || dsel < 0) {
			stCloudDeckStatus->setText(L"Scegli uno slot e un mazzo locale.");
			break;
		}
		// lo slot si chiama come il mazzo, senza il prefisso "[Cloud] ".
		auto name = CloudDeckSlotName(Utils::ToUTF8IfNeeded(std::wstring(cbCloudDeckLocal->getItem(dsel))));
		std::string ydk;
		if(!ReadFile(DeckManager::GetDeckPath(Utils::ToPathString(cbCloudDeckLocal->getItem(dsel))), ydk) || ydk.empty()) {
			stCloudDeckStatus->setText(L"Impossibile leggere questo mazzo.");
			break;
		}
		stCloudDeckStatus->setText(L"Caricamento in corso...");
		QueuePlayerApi("cloud_put", "PUT", "/v1/client/cloud-decks/" + std::to_string(slot + 1), nlohmann::json{ { "name", name }, { "ydk", ydk } }.dump());
		break;
	}
	case BUTTON_CLOUDDECK_DELETE: {
		const auto slot = lstCloudDecks->getSelected();
		if(slot < 0 || slot >= 10 || !cloud_slots[slot].used)
			break;
		if(!cloud_delete_confirming) {
			cloud_delete_confirming = true;
			cloud_wait_shown = -1;
			stCloudDeckStatus->setText(L"Cancella solo lo slot nel cloud: i file sui dispositivi restano. Premi di nuovo per confermare.");
			break;
		}
		cloud_delete_confirming = false;
		cloud_wait_shown = -1;
		stCloudDeckStatus->setText(L"Cancellazione in corso...");
		QueuePlayerApi("cloud_del", "DELETE", "/v1/client/cloud-decks/" + std::to_string(slot + 1));
		break;
	}
	case BUTTON_CLOUD_CLOSE:
		HideElement(wCloud);
		ShowElement(wPlayer);
		break;
	case BUTTON_CLOUD_UPLOAD: {
		const auto sel = cbCloudLocal->getSelected();
		std::string content;
		if(sel < 0 || static_cast<size_t>(sel) >= cloud_local_files.size()) {
			stCloudStatus->setText(L"Nessun replay locale da caricare.");
			break;
		}
		if(!ReadFile(cloud_local_files[sel], content) || content.empty()) {
			stCloudStatus->setText(L"Impossibile leggere questo replay.");
			break;
		}
		stCloudStatus->setText(L"Caricamento in corso...");
		QueuePlayerApi("replay_upload", "POST", "/v1/client/replays", nlohmann::json{ { "yrpx", base64_encode<std::string>(content) } }.dump());
		break;
	}
	case BUTTON_CLOUD_PUBLISH: {
		const auto sel = selected_cloud();
		if(sel < 0) {
			stCloudStatus->setText(L"Seleziona prima un replay dall'elenco.");
			break;
		}
		const std::string title = Utils::ToUTF8IfNeeded(std::wstring(ebCloudTitle->getText()));
		if(title.empty()) {
			stCloudStatus->setText(L"Scrivi un titolo.");
			break;
		}
		stCloudStatus->setText(L"Pubblicazione in corso...");
		QueuePlayerApi("replay_publish", "POST", "/v1/client/replays/" + cloud_ids[sel] + "/publish",
			nlohmann::json{ { "title", title }, { "description", Utils::ToUTF8IfNeeded(std::wstring(ebCloudDesc->getText())) } }.dump());
		break;
	}
	case BUTTON_CLOUD_UNPUBLISH: {
		const auto sel = selected_cloud();
		if(sel < 0) {
			stCloudStatus->setText(L"Seleziona prima un replay dall'elenco.");
			break;
		}
		QueuePlayerApi("replay_unpublish", "DELETE", "/v1/client/replays/" + cloud_ids[sel] + "/publish");
		break;
	}
	case BUTTON_CLOUD_DELETE: {
		const auto sel = selected_cloud();
		if(sel < 0) {
			stCloudStatus->setText(L"Seleziona prima un replay dall'elenco.");
			break;
		}
		QueuePlayerApi("replay_delete", "DELETE", "/v1/client/replays/" + cloud_ids[sel]);
		break;
	}
	}
}

}
