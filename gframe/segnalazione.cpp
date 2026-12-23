#include "segnalazione.h"
#include <algorithm>
#include <cstdint>
#include <nlohmann/json.hpp>
#include "Base64.h"

namespace ygo {

namespace {
bool IsHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
bool IsWord(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

bool IsIPv4(const std::string& t) {
	int groups = 0;
	size_t i = 0;
	while(i <= t.size()) {
		size_t j = i;
		while(j < t.size() && IsDigit(t[j]))
			++j;
		if(j == i || j - i > 3 || std::stoi(t.substr(i, j - i)) > 255)
			return false;
		++groups;
		if(j == t.size())
			return groups == 4;
		if(t[j] != '.')
			return false;
		i = j + 1;
	}
	return false;
}

bool IsIPv6(const std::string& t) {
	if(std::count(t.begin(), t.end(), ':') < 2)
		return false;
	const auto dc = t.find("::");
	if(dc != std::string::npos && t.find("::", dc + 1) != std::string::npos)
		return false;
	int groups = 0, colons = 0;
	size_t len = 0;
	for(const char c : t) {
		if(c == ':') {
			++colons;
			len = 0;
			continue;
		}
		if(!IsHex(c) || ++len > 4)
			return false;
		if(len == 1)
			++groups;
	}
	// senza "::" servono 8 gruppi: cosi' un orario 10:11:12 non e' un indirizzo
	return dc != std::string::npos ? groups <= 7 : (groups == 8 && colons == 7);
}

std::string ReplaceAll(std::string s, const std::string& from, const std::string& to) {
	if(from.empty())
		return s;
	for(size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size())
		s.replace(p, from.size(), to);
	return s;
}

// "/home/<utente>/...", "/Users/<utente>/...", "C:\Users\<utente>\..." (anche con '/') -> "~/..."
std::string PulisciHome(const std::string& s) {
	std::string out;
	for(size_t i = 0; i < s.size();) {
		size_t skip = 0;
		const auto starts = [&](const char* p) { return s.compare(i, std::char_traits<char>::length(p), p) == 0; };
		if(starts("/home/") && (i == 0 || !IsWord(s[i - 1])))
			skip = 6;
		else if(starts("/Users/") && (i == 0 || !IsWord(s[i - 1])))
			skip = 7;
		else if(i + 9 <= s.size() && ((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z')) && s[i + 1] == ':' && (s[i + 2] == '\\' || s[i + 2] == '/') && (s.compare(i + 3, 5, "Users") == 0) && (s[i + 8] == '\\' || s[i + 8] == '/'))
			skip = 9;
		if(!skip) {
			out += s[i++];
			continue;
		}
		size_t j = i + skip;
		while(j < s.size() && s[j] != '/' && s[j] != '\\' && s[j] != ' ' && s[j] != '"' && s[j] != '\'' && s[j] != '\n')
			++j;
		out += '~';
		i = j;
	}
	return out;
}

std::string PulisciIndirizzi(const std::string& s) {
	std::string out;
	for(size_t i = 0; i < s.size();) {
		if(!(IsHex(s[i]) || s[i] == ':' || s[i] == '.') || (i > 0 && IsWord(s[i - 1]))) {
			out += s[i++];
			continue;
		}
		size_t j = i;
		while(j < s.size() && (IsHex(s[j]) || s[j] == ':' || s[j] == '.'))
			++j;
		if(j < s.size() && IsWord(s[j])) { // il pezzo e' dentro una parola (es. "Cade::x")
			out.append(s, i, j - i);
			i = j;
			continue;
		}
		std::string tok = s.substr(i, j - i);
		std::string coda;
		const auto taglia = [&] { coda.insert(coda.begin(), tok.back()); tok.pop_back(); };
		for(int k = 0; k < 2 && !tok.empty() && !IsIPv4(tok) && !IsIPv6(tok) && (tok.back() == '.' || tok.back() == ':'); ++k)
			taglia();
		if(!IsIPv4(tok) && !IsIPv6(tok)) {
			// indirizzo:porta
			const auto c = tok.find(':');
			if(c != std::string::npos && IsIPv4(tok.substr(0, c)) && c + 1 < tok.size() && std::all_of(tok.begin() + static_cast<std::ptrdiff_t>(c) + 1, tok.end(), IsDigit)) {
				out += "<ip>" + tok.substr(c) + coda;
				i = j;
				continue;
			}
			out.append(s, i, j - i);
			i = j;
			continue;
		}
		out += "<ip>" + coda;
		i = j;
	}
	return out;
}
}

std::string UltimeRighe(const std::string& log, size_t max_righe, size_t max_byte) {
	size_t start = log.size(), righe = 0;
	while(start > 0 && righe < max_righe) {
		const size_t fine = log[start - 1] == '\n' ? start - 1 : start; // il '\n' finale appartiene alla riga
		const auto nl = fine == 0 ? std::string::npos : log.rfind('\n', fine - 1);
		const size_t riga = nl == std::string::npos ? 0 : nl + 1;
		if(log.size() - riga > max_byte)
			break;
		start = riga;
		++righe;
	}
	return log.substr(start);
}

std::string PulisciLog(const std::string& log, const std::vector<std::string>& segreti) {
	auto ordinati = segreti;
	std::sort(ordinati.begin(), ordinati.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
	std::string out;
	size_t i = 0;
	while(i <= log.size()) {
		auto nl = log.find('\n', i);
		if(nl == std::string::npos)
			nl = log.size();
		auto riga = log.substr(i, nl - i);
		for(const auto& s : ordinati)
			riga = ReplaceAll(std::move(riga), s, "<id>");
		out += PulisciIndirizzi(PulisciHome(riga));
		if(nl < log.size())
			out += '\n';
		i = nl + 1;
	}
	return out;
}

std::string GzipStored(const std::string& dati) {
	static uint32_t table[256];
	static bool init = false;
	if(!init) {
		for(uint32_t n = 0; n < 256; ++n) {
			uint32_t c = n;
			for(int k = 0; k < 8; ++k)
				c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			table[n] = c;
		}
		init = true;
	}
	uint32_t crc = 0xFFFFFFFFu;
	for(const unsigned char c : dati)
		crc = table[(crc ^ c) & 0xFF] ^ (crc >> 8);
	crc ^= 0xFFFFFFFFu;
	const auto le32 = [](std::string& o, uint32_t v) { for(int k = 0; k < 4; ++k) o += static_cast<char>((v >> (8 * k)) & 0xFF); };
	std::string out("\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\xff", 10);
	size_t pos = 0;
	do {
		const size_t n = std::min<size_t>(65535, dati.size() - pos);
		const bool last = pos + n >= dati.size();
		out += static_cast<char>(last ? 1 : 0);
		out += static_cast<char>(n & 0xFF);
		out += static_cast<char>(n >> 8);
		out += static_cast<char>(~n & 0xFF);
		out += static_cast<char>((~n >> 8) & 0xFF);
		out.append(dati, pos, n);
		pos += n;
	} while(pos < dati.size());
	le32(out, crc);
	le32(out, static_cast<uint32_t>(dati.size()));
	return out;
}

std::string CostruisciCorpo(const Segnalazione& s) {
	nlohmann::json j{ { "dove", s.dove }, { "passi", s.passi }, { "versioneClient", s.versione_client },
		{ "piattaforma", s.piattaforma }, { "versioneOs", s.versione_os } };
	if(!s.dispositivo.empty() && !s.senza_allegati) // il modello del telefono e' fra le cose che «Senza allegati» toglie (D-146)
		j["dispositivo"] = s.dispositivo;
	if(!s.categoria.empty()) {
		j["categoria"] = s.categoria;
		if(s.categoria == "altro")
			j["categoriaAltro"] = s.categoria_altro;
	}
	if(s.ha_ipotesi) {
		nlohmann::json i{ { "codice", s.ipotesi.codice }, { "esito", s.ipotesi.esito } };
		if(!s.ipotesi.correzione.empty())
			i["correzione"] = s.ipotesi.correzione;
		j["ipotesi"] = std::move(i);
	}
	if(!s.senza_allegati) {
		nlohmann::json a = nlohmann::json::object();
		if(!s.log_gzip.empty())
			a["log"] = base64_encode<std::string>(s.log_gzip);
		if(!s.eventi_json.empty())
			a["eventi"] = nlohmann::json::parse(s.eventi_json);
		if(!s.schermate.empty()) {
			auto arr = nlohmann::json::array();
			for(const auto& img : s.schermate)
				arr.push_back(base64_encode<std::string>(reinterpret_cast<const char*>(img.data()), img.size()));
			a["schermate"] = std::move(arr);
		}
		if(!s.replay.empty())
			a["replay"] = base64_encode<std::string>(s.replay);
		if(!a.empty())
			j["allegati"] = std::move(a);
	}
	return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::wstring ElencoAllegati(const Segnalazione& s) {
	// Testo di «Legale» (D-146), composto con quello che parte davvero. Le versioni sono campi obbligatori del bot.
	const std::wstring sempre = L"Parte sempre: il testo che scrivi, la piattaforma e le versioni del client e del sistema.";
	if(s.senza_allegati)
		return sempre + L"\nNessun allegato.";
	std::vector<std::wstring> voci;
	if(!s.replay.empty())
		voci.push_back(L"il replay della partita");
	if(!s.log_gzip.empty())
		voci.push_back(L"il log del client");
	if(!s.eventi_json.empty())
		voci.push_back(L"gli ultimi passaggi fra le schermate (solo nomi tecnici)");
	if(!s.dispositivo.empty())
		voci.push_back(L"il modello del telefono");
	std::wstring o = sempre;
	if(!voci.empty()) {
		o += L"\nInsieme alla segnalazione inviamo: ";
		for(size_t i = 0; i < voci.size(); ++i)
			o += (i == 0 ? L"" : (i + 1 == voci.size() ? L" e " : L", ")) + voci[i];
		o += L".";
	}
	if(!s.schermate.empty())
		o += L"\nE fino a 3 schermate, che puoi guardare e togliere una per una. Possono mostrare nomi e messaggi della partita: toglile se non vuoi mandarle.";
	if(!voci.empty() || !s.schermate.empty())
		o += L"\nServono solo a capire il problema. Li vede lo staff, li conserviamo come descritto nell'informativa sulla privacy. Se non vuoi inviarli, tocca «Senza allegati».";
	return o;
}

}
