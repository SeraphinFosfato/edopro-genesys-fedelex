// FASE 131b (D-146): ripulitura del log, ultime righe, gzip e corpo del POST.
#include <cstdio>
#include <nlohmann/json.hpp>
#include "segnalazione.h"
#include "Base64.h"

int RunSegnalazioneTests();

using namespace ygo;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
	if(!ok) {
		++failures;
		std::printf("  FAIL  %s\n", what);
	}
}
// Rilegge un gzip a blocchi "stored" e ne ritorna il contenuto ("" + ok=false se la forma e' sbagliata).
std::string Unstored(const std::string& g, bool& ok) {
	ok = g.size() >= 18 && g[0] == '\x1f' && g[1] == '\x8b' && g[2] == 8;
	std::string out;
	size_t p = 10;
	while(ok) {
		if(p + 5 > g.size()) { ok = false; break; }
		const bool last = g[p] & 1;
		const size_t n = static_cast<unsigned char>(g[p + 1]) | (static_cast<unsigned char>(g[p + 2]) << 8);
		const size_t nn = static_cast<unsigned char>(g[p + 3]) | (static_cast<unsigned char>(g[p + 4]) << 8);
		if((n ^ 0xFFFF) != nn || p + 5 + n + 8 > g.size()) { ok = false; break; }
		out.append(g, p + 5, n);
		p += 5 + n;
		if(last)
			break;
	}
	return out;
}
}

int RunSegnalazioneTests() {
	failures = 0;
	const std::vector<std::string> seg = { "tok_ABC123", "987654321", "" };

	// cancello 1: percorsi
	check(PulisciLog("apro /home/mario/.local/share/edopro/config.json", {}) == "apro ~/.local/share/edopro/config.json", "home Linux");
	check(PulisciLog("apro /Users/mario/x", {}) == "apro ~/x", "home macOS");
	check(PulisciLog("C:\\Users\\mario\\AppData\\Local\\edopro\\error.log", {}) == "~\\AppData\\Local\\edopro\\error.log", "home Windows con backslash");
	check(PulisciLog("D:/Users/mario/x.txt", {}) == "~/x.txt", "home Windows con slash");
	check(PulisciLog("/opt/home/x e /homes/y", {}) == "/opt/home/x e /homes/y", "non e' una home");
	// indirizzi
	check(PulisciLog("connesso a 192.168.1.20 ok", {}) == "connesso a <ip> ok", "IPv4");
	check(PulisciLog("connesso a 192.168.1.20:7911.", {}) == "connesso a <ip>:7911.", "IPv4 con porta e punto finale");
	check(PulisciLog("da [2001:db8::ff00:42:8329]:80", {}) == "da [<ip>]:80", "IPv6 compresso");
	check(PulisciLog("da 2001:0db8:0000:0000:0000:ff00:0042:8329", {}) == "da <ip>", "IPv6 intero");
	check(PulisciLog("loopback ::1 e fe80::", {}) == "loopback <ip> e <ip>", "IPv6 corti");
	check(PulisciLog("999.1.1.1 e 1.2.3", {}) == "999.1.1.1 e 1.2.3", "non e' un IPv4");
	// segreti
	check(PulisciLog("credenziale=tok_ABC123 utente 987654321.", seg) == "credenziale=<id> utente <id>.", "credenziale e id");
	// righe senza dati invariate
	const std::string pulita = "[2026-12-23 10:11:12] Online gate: build 41, min 40 (Cade::Foo v0.10.4-alpha, Windows 10.0.19045)\nsecondo rigo\n";
	check(PulisciLog(pulita, seg) == pulita, "righe senza dati invariate (orario, Cade::, versioni)");
	check(PulisciLog("", seg).empty() && PulisciLog("a\n", seg) == "a\n", "vuoto e newline finale");

	// ultime righe
	check(UltimeRighe("a\nb\nc\n", 2, 100) == "b\nc\n", "ultime 2 righe");
	check(UltimeRighe("a\nb\nc", 2, 100) == "b\nc", "senza newline finale");
	check(UltimeRighe("a\nb\n", 10, 100) == "a\nb\n", "meno righe del tetto");
	check(UltimeRighe("aaaa\nbb\ncc\n", 10, 6) == "bb\ncc\n", "tetto in byte: si tagliano le piu' vecchie, mai a meta' riga");
	check(UltimeRighe("", 5, 5).empty(), "log vuoto");

	// gzip
	for(const auto& d : std::vector<std::string>{ std::string(), std::string("ciao"), std::string(70000, 'x') }) {
		bool ok = false;
		const auto g = GzipStored(d);
		check(Unstored(g, ok) == d && ok, "gzip stored: contenuto e blocchi");
	}
	check(GzipStored(std::string(LOG_RAW_MAX, 'a')).size() < 256 * 1024, "log al tetto: il gzip resta sotto i 256 KiB del bot");

	// cancello 3: corpo
	Segnalazione s;
	s.dove = "Menu principale";
	s.passi = "Non parte";
	s.versione_client = "0.10.4-alpha";
	s.piattaforma = "linux";
	s.versione_os = "Arch";
	s.log_gzip = GzipStored("riga\n");
	s.eventi_json = "[{\"t\":0,\"tipo\":\"avvio\",\"nome\":\"x\"}]";
	s.schermate = { { 0xff, 0xd8, 0xff, 1 }, { 0xff, 0xd8, 0xff, 2 } };
	s.replay = "yrpx";
	{ // senza categoria, con tutti gli allegati
		const auto j = nlohmann::json::parse(CostruisciCorpo(s));
		check(j["dove"] == "Menu principale" && j["piattaforma"] == "linux" && j["versioneClient"] == "0.10.4-alpha" && j["versioneOs"] == "Arch", "corpo: campi di base");
		check(!j.contains("categoria") && !j.contains("dispositivo") && !j.contains("ipotesi"), "corpo: niente chiavi facoltative vuote");
		check(j["allegati"].contains("log") && j["allegati"]["eventi"].is_array() && j["allegati"]["schermate"].size() == 2 && j["allegati"].contains("replay"), "corpo: allegati completi");
		check(j["allegati"]["schermate"][0].get<std::string>() == base64_encode<std::string>(std::string("\xff\xd8\xff\x01", 4)), "corpo: schermata JPEG in base64");
		check(j["allegati"]["log"].get<std::string>().rfind("H4sI", 0) == 0, "corpo: il log e' base64 di gzip");
	}
	{ // una categoria
		s.categoria = "aggiornamento";
		const auto j = nlohmann::json::parse(CostruisciCorpo(s));
		check(j["categoria"] == "aggiornamento" && !j.contains("categoriaAltro"), "corpo: categoria con codice");
	}
	{ // altro con testo, dispositivo Android, ipotesi corretta
		s.categoria = "altro";
		s.categoria_altro = "Si blocca il mazzo";
		s.dispositivo = "Pixel 7";
		s.ha_ipotesi = true;
		s.ipotesi = { "giro_a_vuoto", "corretta", "era un altro problema" };
		const auto j = nlohmann::json::parse(CostruisciCorpo(s));
		check(j["categoria"] == "altro" && j["categoriaAltro"] == "Si blocca il mazzo", "corpo: altro con testo");
		check(j["dispositivo"] == "Pixel 7" && j["ipotesi"]["codice"] == "giro_a_vuoto" && j["ipotesi"]["esito"] == "corretta" && j["ipotesi"]["correzione"] == "era un altro problema", "corpo: dispositivo e ipotesi corretta");
		s.ipotesi = { "giro_a_vuoto", "confermata", "" };
		const auto k = nlohmann::json::parse(CostruisciCorpo(s));
		check(!k["ipotesi"].contains("correzione"), "corpo: ipotesi confermata senza correzione");
	}
	{ // cancello 3b: «Senza allegati» toglie tutto, schermate comprese
		s.senza_allegati = true;
		const auto j = nlohmann::json::parse(CostruisciCorpo(s));
		check(!j.contains("allegati") && j["dove"] == "Menu principale" && j["piattaforma"] == "linux" && j["categoria"] == "altro", "senza allegati: solo testo e piattaforma");
		check(!j.contains("dispositivo"), "senza allegati: niente modello del telefono");
		check(ElencoAllegati(s).find(L"Nessun allegato") != std::wstring::npos && ElencoAllegati(s).find(L"modello") == std::wstring::npos, "senza allegati: l'elenco lo dice");
		s.senza_allegati = false;
		const auto e = ElencoAllegati(s);
		check(e.find(L"schermate") != std::wstring::npos && e.find(L"replay") != std::wstring::npos, "elenco: schermate e replay");
		check(e.find(L"il modello del telefono") != std::wstring::npos && e.find(L"Possono mostrare nomi e messaggi") != std::wstring::npos, "elenco: modello e avviso sulle schermate (Legale)");
		check(e.find(L"Li vede lo staff") != std::wstring::npos && e.find(L"informativa") != std::wstring::npos && e.find(L"«Senza allegati»") != std::wstring::npos, "elenco: chi li vede, informativa, Senza allegati (Legale)");
	}
	{ // UTF-8 non valido nel testo: non butta giu' l'invio
		s.passi = std::string("ok \xff\xfe fine");
		check(!CostruisciCorpo(s).empty(), "corpo: UTF-8 non valido sostituito");
	}
	return failures;
}
