// FASE 131b (D-146): le quattro ipotesi, le soglie, la memoria e lo svuotamento.
#include <cstdio>
#include "rilevamento_blocco.h"

int RunRilevamentoBloccoTests();

using namespace ygo;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
	if(!ok) {
		++failures;
		std::printf("  FAIL  %s\n", what);
	}
}
EventoBlocco Ev(long long t_s, EventoTipo tipo, const char* nome, const char* esito = "") {
	return { t_s * 1000, tipo, nome, esito };
}
}

int RunRilevamentoBloccoTests() {
	failures = 0;
	using T = EventoTipo;
	using I = IpotesiBlocco;
	{ // aggiornamento_fallito: 2 di fila; uno solo no; un successo azzera
		RilevamentoBlocco r;
		check(r.Registra(Ev(0, T::Aggiornamento, "installa", "fallito")) == I::Nessuna, "aggiornamento: 1 tentativo non basta");
		check(r.Registra(Ev(10, T::Aggiornamento, "installa", "fallito")) == I::AggiornamentoFallito, "aggiornamento: 2 falliti di fila");
		RilevamentoBlocco q;
		q.Registra(Ev(0, T::Aggiornamento, "installa", "fallito"));
		q.Registra(Ev(5, T::Aggiornamento, "installa", "riuscito"));
		check(q.Registra(Ev(10, T::Aggiornamento, "installa", "fallito")) == I::Nessuna, "aggiornamento: un successo in mezzo azzera");
	}
	{ // azione_ripetuta: stesso errore 3 volte in 5 minuti
		RilevamentoBlocco r;
		check(r.Registra(Ev(0, T::Errore, "carica_mazzo")) == I::Nessuna && r.Registra(Ev(60, T::Errore, "carica_mazzo")) == I::Nessuna, "errore: sotto soglia");
		check(r.Registra(Ev(120, T::Errore, "carica_mazzo")) == I::AzioneRipetuta, "errore: 3 volte in 5 minuti");
		RilevamentoBlocco q;
		q.Registra(Ev(0, T::Errore, "a"));
		q.Registra(Ev(100, T::Errore, "b"));
		check(q.Registra(Ev(200, T::Errore, "a")) == I::Nessuna, "errore: errori diversi non si sommano");
		RilevamentoBlocco w;
		w.Registra(Ev(0, T::Errore, "a"));
		w.Registra(Ev(200, T::Errore, "a"));
		check(w.Registra(Ev(400, T::Errore, "a")) == I::Nessuna, "errore: fuori dai 5 minuti");
	}
	{ // giro_a_vuoto: A<->B 4 volte in 60 secondi
		RilevamentoBlocco r;
		const char* nomi[] = { "menu", "mazzi", "menu", "mazzi", "menu" };
		I last = I::Nessuna;
		for(int i = 0; i < 5; ++i) {
			last = r.Registra(Ev(i * 5, T::Schermata, nomi[i]));
			if(i < 4)
				check(last == I::Nessuna, "giro: sotto soglia");
		}
		check(last == I::GiroAVuoto, "giro: 4 passaggi fra le stesse due schermate in 60 s");
		RilevamentoBlocco q;
		I l2 = I::Nessuna;
		for(int i = 0; i < 5; ++i)
			l2 = q.Registra(Ev(i * 30, T::Schermata, nomi[i]));
		check(l2 == I::Nessuna, "giro: troppo lento (30 s a passaggio)");
		RilevamentoBlocco w;
		const char* tre[] = { "menu", "mazzi", "replay", "menu", "mazzi" };
		I l3 = I::Nessuna;
		for(int i = 0; i < 5; ++i)
			l3 = w.Registra(Ev(i * 5, T::Schermata, tre[i]));
		check(l3 == I::Nessuna, "giro: tre schermate diverse non sono un giro");
	}
	{ // tasto_ripetuto: lo stesso tasto 5 volte in 10 s, niente in mezzo
		RilevamentoBlocco r;
		for(int i = 0; i < 4; ++i)
			check(r.Registra(Ev(i, T::Azione, "tasto_7")) == I::Nessuna, "tasto: sotto soglia");
		check(r.Registra(Ev(4, T::Azione, "tasto_7")) == I::TastoRipetuto, "tasto: 5 volte di fila in 10 s");
		RilevamentoBlocco q;
		for(int i = 0; i < 4; ++i)
			q.Registra(Ev(i, T::Azione, "tasto_7"));
		q.Registra(Ev(4, T::Schermata, "lan"));
		check(q.Registra(Ev(5, T::Azione, "tasto_7")) == I::Nessuna, "tasto: una schermata in mezzo vuol dire che ha risposto");
		RilevamentoBlocco w;
		for(int i = 0; i < 4; ++i)
			w.Registra(Ev(i * 3, T::Azione, "tasto_7"));
		check(w.Registra(Ev(12, T::Azione, "tasto_7")) == I::Nessuna, "tasto: piu' lento di 10 s per cinque clic");
		RilevamentoBlocco z;
		for(int i = 0; i < 4; ++i)
			z.Registra(Ev(i, T::Azione, i % 2 ? "tasto_7" : "tasto_8"));
		check(z.Registra(Ev(4, T::Azione, "tasto_7")) == I::Nessuna, "tasto: tasti diversi non si sommano");
	}
	{ // avvio_interrotto
		RilevamentoBlocco r;
		check(r.Registra(Ev(0, T::Avvio, "avvio_pulito")) == I::Nessuna, "avvio pulito: niente");
		check(r.Registra(Ev(1, T::Avvio, "chiusura_non_pulita")) == I::AvvioInterrotto, "avvio dopo chiusura non pulita");
	}
	{ // una sola proposta per ipotesi a sessione, anche dopo lo svuotamento
		RilevamentoBlocco r;
		check(r.Registra(Ev(0, T::Avvio, "chiusura_non_pulita")) == I::AvvioInterrotto, "prima proposta");
		check(r.Registra(Ev(1, T::Avvio, "chiusura_non_pulita")) == I::Nessuna, "non ripropone");
		r.Svuota();
		check(r.Registra(Ev(2, T::Avvio, "chiusura_non_pulita")) == I::Nessuna, "non ripropone dopo lo svuotamento");
	}
	{ // memoria: 10 minuti e 200 eventi
		RilevamentoBlocco r;
		r.Registra(Ev(0, T::Azione, "a"));
		r.Registra(Ev(100, T::Azione, "b"));
		r.Registra(Ev(601, T::Azione, "c"));
		check(r.Eventi().size() == 2 && r.Eventi().front().nome == "b", "memoria: oltre 10 minuti esce");
		RilevamentoBlocco q;
		for(int i = 0; i < 250; ++i)
			q.Registra(Ev(i, T::Azione, "a"));
		check(q.Eventi().size() == 200 && q.Eventi().front().t_ms == 50 * 1000, "memoria: al massimo 200, i piu' vecchi escono");
	}
	{ // niente testo libero
		check(NomeEventoSicuro("carica_mazzo") == "carica_mazzo", "nome tecnico passa");
		check(NomeEventoSicuro("Mazzo di Mario") == "altro" && NomeEventoSicuro("") == "altro" && NomeEventoSicuro(std::string(41, 'a')) == "altro", "testo libero -> altro");
		RilevamentoBlocco r;
		r.Registra(Ev(0, T::Errore, "Errore: /home/mario", "Esito libero!"));
		check(r.Eventi().back().nome == "altro" && r.Eventi().back().esito == "altro", "Registra ripulisce nome ed esito");
		check(r.EventiJson().find("mario") == std::string::npos, "il JSON non contiene il testo libero");
	}
	{ // schermate: 3 al massimo, la piu' vecchia esce; svuotamenti
		RilevamentoBlocco r;
		for(int i = 1; i <= 4; ++i)
			r.AggiungiSchermata({ i * 1000LL, I::AzioneRipetuta, { static_cast<unsigned char>(i) } });
		check(r.Schermate().size() == 3 && r.Schermate().front().jpeg[0] == 2 && r.Schermate().back().jpeg[0] == 4, "schermate: 3, esce la piu' vecchia");
		r.TogliSchermata(0);
		check(r.Schermate().size() == 2 && r.Schermate().front().jpeg[0] == 3, "schermate: tolta una per una");
		r.RifiutaProposta();
		check(r.Schermate().empty(), "schermate: rifiuto o chiusura della proposta");
		r.AggiungiSchermata({ 0, I::GiroAVuoto, { 1 } });
		r.Registra(Ev(0, T::Azione, "a"));
		r.Svuota();
		check(r.Schermate().empty() && r.Eventi().empty(), "uscita e dopo l'invio: eventi e schermate vuoti");
		RilevamentoBlocco q; // la schermata legata a un evento fuori finestra esce con lui
		q.AggiungiSchermata({ 0, I::GiroAVuoto, { 1 } });
		q.Registra(Ev(700, T::Azione, "a"));
		check(q.Schermate().empty(), "schermate: oltre i 10 minuti escono come gli eventi");
	}
	return failures;
}
