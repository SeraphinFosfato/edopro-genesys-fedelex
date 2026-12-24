#ifndef RILEVAMENTO_BLOCCO_H
#define RILEVAMENTO_BLOCCO_H

// FASE 131b (D-146): rilevamento del blocco, solo sul dispositivo e solo in memoria. Logica pura (nessuna GUI),
// provata in tests/rilevamento_blocco_tests.cpp. Gli eventi non portano testo libero: il nome e' un identificatore
// ristretto a [a-z0-9_], tutto il resto diventa "altro".

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace ygo {

enum class EventoTipo { Schermata, Azione, Errore, Avvio, Aggiornamento };

struct EventoBlocco {
	long long t_ms = 0;
	EventoTipo tipo = EventoTipo::Azione;
	std::string nome;
	std::string esito; // facoltativo, stesso alfabeto del nome
};

enum class IpotesiBlocco { Nessuna, AggiornamentoFallito, AzioneRipetuta, GiroAVuoto, AvvioInterrotto, TastoRipetuto };

const char* IpotesiCodice(IpotesiBlocco i); // il codice che parte nel corpo ("aggiornamento_fallito", ...)
const char* EventoTipoNome(EventoTipo t);
// Frase mostrata al giocatore, detta onestamente (D-146).
const wchar_t* IpotesiDomanda(IpotesiBlocco i);

struct Schermata {
	long long t_ms = 0; // istante dell'evento sospetto a cui e' legata
	IpotesiBlocco ipotesi = IpotesiBlocco::Nessuna;
	std::vector<unsigned char> jpeg;
};

class RilevamentoBlocco {
public:
	// Valori iniziali (D-146), vedi il rapporto di 131b per la taratura.
	static constexpr long long FINESTRA_MS = 10 * 60 * 1000;
	static constexpr size_t EVENTI_MAX = 200;
	static constexpr int AGG_FALLITI = 2;
	static constexpr int ERRORE_VOLTE = 3;
	static constexpr long long ERRORE_FINESTRA_MS = 5 * 60 * 1000;
	static constexpr int GIRO_VOLTE = 4;
	static constexpr long long GIRO_FINESTRA_MS = 60 * 1000;
	// stesso tasto di fila senza che si apra niente: valori iniziali scelti il 2026-12-24, da tarare come gli altri
	static constexpr int TASTO_VOLTE = 5;
	static constexpr long long TASTO_FINESTRA_MS = 10 * 1000;
	static constexpr size_t SCHERMATE_MAX = 3;

	// Registra l'evento. Se fa scattare un'ipotesi non ancora proposta in questa sessione la ritorna
	// (e la segna come proposta: «Non ora» non la ripropone); altrimenti Nessuna.
	IpotesiBlocco Registra(EventoBlocco ev);
	const std::deque<EventoBlocco>& Eventi() const { return eventi_; }
	std::string EventiJson() const; // array JSON; `t` = secondi (<=0) prima dell'ultimo evento

	// Schermate: al massimo 3, le piu' recenti. Solo memoria.
	void AggiungiSchermata(Schermata s);
	const std::vector<Schermata>& Schermate() const { return schermate_; }
	void TogliSchermata(size_t i);
	void RifiutaProposta() { schermate_.clear(); } // il giocatore rifiuta o chiude la proposta senza aprire la segnalazione
	void Svuota(); // all'uscita e dopo l'invio: eventi e schermate (le ipotesi proposte restano: una sola proposta a sessione)

private:
	std::deque<EventoBlocco> eventi_;
	std::vector<Schermata> schermate_;
	bool proposta_[6] = {};
};

// Nome sicuro per un evento: minuscole, cifre, '_' ; al massimo 40 caratteri. Altro -> "altro".
std::string NomeEventoSicuro(const std::string& nome);

}

#endif
