#include "rilevamento_blocco.h"
#include <algorithm>
#include <nlohmann/json.hpp>

namespace ygo {

namespace {
constexpr int idx(IpotesiBlocco i) { return static_cast<int>(i); }

// Coppia non ordinata di schermate consecutive: A->B e B->A contano come lo stesso giro.
bool StessaCoppia(const EventoBlocco& a0, const EventoBlocco& a1, const EventoBlocco& b0, const EventoBlocco& b1) {
	return (a0.nome == b0.nome && a1.nome == b1.nome) || (a0.nome == b1.nome && a1.nome == b0.nome);
}
}

std::string NomeEventoSicuro(const std::string& nome) {
	if(nome.empty() || nome.size() > 40)
		return "altro";
	for(const char c : nome)
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
			return "altro";
	return nome;
}

const char* IpotesiCodice(IpotesiBlocco i) {
	switch(i) {
	case IpotesiBlocco::AggiornamentoFallito: return "aggiornamento_fallito";
	case IpotesiBlocco::AzioneRipetuta: return "azione_ripetuta";
	case IpotesiBlocco::GiroAVuoto: return "giro_a_vuoto";
	case IpotesiBlocco::AvvioInterrotto: return "avvio_interrotto";
	case IpotesiBlocco::TastoRipetuto: return "tasto_ripetuto";
	default: return "";
	}
}

const char* EventoTipoNome(EventoTipo t) {
	switch(t) {
	case EventoTipo::Schermata: return "schermata";
	case EventoTipo::Azione: return "azione";
	case EventoTipo::Errore: return "errore";
	case EventoTipo::Avvio: return "avvio";
	default: return "aggiornamento";
	}
}

const wchar_t* IpotesiDomanda(IpotesiBlocco i) {
	switch(i) {
	case IpotesiBlocco::AggiornamentoFallito: return L"Sembra che l'aggiornamento non riesca a installarsi. È così?";
	case IpotesiBlocco::AzioneRipetuta: return L"Sembra che la stessa operazione continui a dare errore. È così?";
	case IpotesiBlocco::GiroAVuoto: return L"Sembra che il client torni di continuo alla stessa schermata. È così?";
	case IpotesiBlocco::AvvioInterrotto: return L"L'ultima volta il client si è chiuso all'improvviso. Vuoi segnalarlo?";
	case IpotesiBlocco::TastoRipetuto: return L"Sembra che un tasto non risponda: l'hai premuto più volte di fila. È così?";
	default: return L"";
	}
}

IpotesiBlocco RilevamentoBlocco::Registra(EventoBlocco ev) {
	ev.nome = NomeEventoSicuro(ev.nome);
	ev.esito = ev.esito.empty() ? std::string{} : NomeEventoSicuro(ev.esito);
	eventi_.push_back(ev);
	while(eventi_.size() > EVENTI_MAX || (!eventi_.empty() && ev.t_ms - eventi_.front().t_ms > FINESTRA_MS))
		eventi_.pop_front();
	// anche le schermate escono con la stessa finestra: legate a un evento che non c'e' piu' non servono
	schermate_.erase(std::remove_if(schermate_.begin(), schermate_.end(), [&](const Schermata& s) { return ev.t_ms - s.t_ms > FINESTRA_MS; }), schermate_.end());

	IpotesiBlocco hit = IpotesiBlocco::Nessuna;
	switch(ev.tipo) {
	case EventoTipo::Avvio:
		if(ev.nome == "chiusura_non_pulita")
			hit = IpotesiBlocco::AvvioInterrotto;
		break;
	case EventoTipo::Aggiornamento: {
		int run = 0; // tentativi falliti di fila, contando dalla fine
		for(auto it = eventi_.rbegin(); it != eventi_.rend(); ++it) {
			if(it->tipo != EventoTipo::Aggiornamento)
				continue;
			if(it->esito != "fallito")
				break;
			++run;
		}
		if(run >= AGG_FALLITI && ev.esito == "fallito")
			hit = IpotesiBlocco::AggiornamentoFallito;
		break;
	}
	case EventoTipo::Errore: {
		int n = 0;
		for(const auto& e : eventi_)
			if(e.tipo == EventoTipo::Errore && e.nome == ev.nome && ev.t_ms - e.t_ms <= ERRORE_FINESTRA_MS)
				++n;
		if(n >= ERRORE_VOLTE)
			hit = IpotesiBlocco::AzioneRipetuta;
		break;
	}
	case EventoTipo::Azione: {
		// lo stesso tasto di fila: qualunque altro evento in mezzo (una schermata, un errore) vuol dire che il tasto ha risposto
		int run = 0;
		for(auto it = eventi_.rbegin(); it != eventi_.rend() && it->tipo == EventoTipo::Azione && it->nome == ev.nome && ev.t_ms - it->t_ms <= TASTO_FINESTRA_MS; ++it)
			++run;
		if(run >= TASTO_VOLTE)
			hit = IpotesiBlocco::TastoRipetuto;
		break;
	}
	case EventoTipo::Schermata: {
		std::vector<const EventoBlocco*> sc;
		for(const auto& e : eventi_)
			if(e.tipo == EventoTipo::Schermata && ev.t_ms - e.t_ms <= GIRO_FINESTRA_MS)
				sc.push_back(&e);
		if(sc.size() >= 2) {
			const auto* last0 = sc[sc.size() - 2];
			const auto* last1 = sc.back();
			int passaggi = 0;
			for(size_t i = 1; i < sc.size(); ++i)
				if(sc[i - 1]->nome != sc[i]->nome && StessaCoppia(*sc[i - 1], *sc[i], *last0, *last1))
					++passaggi;
			if(passaggi >= GIRO_VOLTE && last0->nome != last1->nome)
				hit = IpotesiBlocco::GiroAVuoto;
		}
		break;
	}
	default:
		break;
	}
	if(hit == IpotesiBlocco::Nessuna || proposta_[idx(hit)])
		return IpotesiBlocco::Nessuna;
	proposta_[idx(hit)] = true;
	return hit;
}

std::string RilevamentoBlocco::EventiJson() const {
	// `t` in secondi (intero) prima dell'ultimo evento: l'orologio del dispositivo non esce
	auto arr = nlohmann::json::array();
	const long long fine = eventi_.empty() ? 0 : eventi_.back().t_ms;
	for(const auto& e : eventi_) {
		nlohmann::json j{ { "t", -((fine - e.t_ms) / 1000) }, { "tipo", EventoTipoNome(e.tipo) }, { "nome", e.nome } };
		if(!e.esito.empty())
			j["esito"] = e.esito;
		arr.push_back(std::move(j));
	}
	return arr.dump();
}

void RilevamentoBlocco::AggiungiSchermata(Schermata s) {
	schermate_.push_back(std::move(s));
	if(schermate_.size() > SCHERMATE_MAX)
		schermate_.erase(schermate_.begin());
}

void RilevamentoBlocco::TogliSchermata(size_t i) {
	if(i < schermate_.size())
		schermate_.erase(schermate_.begin() + static_cast<std::ptrdiff_t>(i));
}

void RilevamentoBlocco::Svuota() {
	eventi_.clear();
	schermate_.clear();
}

}
