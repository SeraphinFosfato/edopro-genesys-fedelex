#ifndef SEGNALAZIONE_H
#define SEGNALAZIONE_H

// FASE 131b (D-146): cosa parte dal client quando il giocatore segnala un problema. Logica pura, provata in
// tests/segnalazione_tests.cpp. Contratto: POST /v1/client/bug-reports (design/judge/ponte.md, vault).

#include <string>
#include <vector>

namespace ygo {

// Righe del log (UTF-8, '\n') da mandare: le ultime `max_righe`, al massimo `max_byte` (si taglia dalle piu' vecchie).
std::string UltimeRighe(const std::string& log, size_t max_righe, size_t max_byte);

// Ripulitura (D-146): cartella home con utente -> "~", IPv4 e IPv6 -> "<ip>", ogni stringa di `segreti`
// (credenziale, id Telegram, token noti al client; le vuote si ignorano) -> "<id>". Le righe senza dati restano identiche.
std::string PulisciLog(const std::string& log, const std::vector<std::string>& segreti);

// Contenitore gzip valido ma senza compressione (blocchi "stored"): evita una dipendenza di link su tre piattaforme.
// ponytail: il tetto del bot e' 256 KiB di gzip, quindi `UltimeRighe` si ferma a LOG_RAW_MAX; con zlib il log entrerebbe intero.
std::string GzipStored(const std::string& dati);
constexpr size_t LOG_RIGHE_MAX = 2000;
constexpr size_t LOG_RAW_MAX = 250 * 1024;

struct IpotesiInvio {
	std::string codice;
	std::string esito; // "confermata" | "corretta"
	std::string correzione;
};

struct Segnalazione {
	std::string dove, passi, versione_client, piattaforma, versione_os, dispositivo;
	std::string categoria; // codice dal bot, oppure "altro"
	std::string categoria_altro;
	bool ha_ipotesi = false;
	IpotesiInvio ipotesi;
	bool senza_allegati = false;
	std::string log_gzip; // vuoto = niente log
	std::string eventi_json; // vuoto = niente eventi
	std::vector<std::vector<unsigned char>> schermate; // JPEG, gia' scelte dal giocatore
	std::string replay; // yrpX grezzo, vuoto = niente
};

// Corpo JSON del POST. Con `senza_allegati` esce solo il testo e la piattaforma (nessuna chiave `allegati`).
std::string CostruisciCorpo(const Segnalazione& s);

// Cosa elenca la finestra prima dell'invio (D-146: «cosa parte»); righe separate da '\n'.
std::wstring ElencoAllegati(const Segnalazione& s);

}

#endif
