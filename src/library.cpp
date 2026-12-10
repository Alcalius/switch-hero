#include "library.hpp"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace fret {
bool operator==(const LibraryEntry &a, const LibraryEntry &b) {
    return a.folder == b.folder && a.name == b.name && a.artist == b.artist && a.error == b.error &&
           a.signature == b.signature && a.genre == b.genre && a.language == b.language && a.intensity == b.intensity;
}

namespace {
std::string lowerAscii(std::string s) {
    for (auto &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool has(const std::string &text, const char *what) { return text.find(what) != std::string::npos; }
} // namespace

std::string genreKey(const std::string &genre) {
    std::string g = lowerAscii(genre);
    const auto a = g.find_first_not_of(" \t"), b = g.find_last_not_of(" \t");
    g = a == std::string::npos ? std::string() : g.substr(a, b - a + 1);
    if (has(g, "reggaet") || has(g, "regueton") || has(g, "urbano"))
        return "reggaeton";
    if (has(g, "hip") || has(g, "rap"))
        return "hip-hop";
    if (has(g, "metal"))
        return "metal";
    if (has(g, "punk"))
        return "punk";
    if (has(g, "latin"))
        return "latin";
    if (has(g, "pop"))
        return g == "pop rock" || g == "pop-rock" ? "rock" : "pop";
    if (has(g, "rock") || has(g, "grunge"))
        return "rock";
    if (has(g, "electr") || has(g, "edm") || has(g, "dance") || has(g, "techno") || has(g, "house"))
        return "electronic";
    if (has(g, "indie") || has(g, "alternative"))
        return "indie";
    return g;
}

std::string guessLanguage(const std::string &name, const std::string &artist, const std::string &genre,
                          const std::string &declared) {
    const std::string d = lowerAscii(declared);
    if (!d.empty()) {
        if (has(d, "span") || has(d, "espa") || d == "es")
            return "es";
        if (has(d, "port") || d == "pt" || d == "pt-br")
            return "pt";
        if (has(d, "engl") || has(d, "ingl") || d == "en")
            return "en";
        return "other";
    }
    const std::string g = lowerAscii(genre), who = lowerAscii(artist);
    const std::string text = " " + lowerAscii(name) + " ";
    // Genres that all but say it.
    for (const char *k : {"reggaet", "regueton", "latin", "cumbia", "salsa", "bachata", "ranchera", "corrido", "banda",
                          "norte", "mariachi", "bolero", "en espa", "espanol", "urbano", "regional mex", "merengue"})
        if (has(g, k))
            return "es";
    for (const char *k : {"sertanejo", "mpb", "forro", "pagode", "samba", "axe", "bossa"})
        if (has(g, k))
            return "pt";
    for (const char *k : {"k-pop", "kpop", "j-pop", "jpop", "j-rock", "jrock", "anime", "visual kei"})
        if (has(g, k))
            return "other";
    // Artists that sing in Spanish, as a library of downloads usually has them.
    static const char *const spanishArtists[] = {
        "karol g", "bad bunny", "farruko", "anuel", "maluma", "j balvin", "daddy yankee", "ozuna", "shakira", "man\xc3\xa1",
        "soda stereo", "caifanes", "caf\xc3\xa9 tacvba", "cafe tacvba", "molotov", "h\xc3\xa9roes del silencio", "heroes del silencio",
        "enanitos verdes", "prisioneros", "la ley", "zo\xc3\xa9", "moderatto", "camila", "reik", "jesse & joy", "sin bandera",
        "juanes", "enrique iglesias", "ricky martin", "luis miguel", "rosal\xc3\xad" "a", "peso pluma", "grupo frontera",
        "natanael cano", "reyli", "panda", "divisi\xc3\xb3n min\xc3\xbascula", "kinky", "fobia", "el tri", "fabulosos cadillacs",
        "babas\xc3\xb3nicos", "mago de oz", "m\xc3\xa4go de oz", "extremoduro", "oreja de van gogh", "canto del loco", "mecano",
        "aventura", "romeo santos", "prince royce", "wisin", "yandel", "nicky jam", "myke towers", "rauw alejandro", "sech",
        "feid", "cazzu", "nathy peluso", "bizarrap", "quevedo", "duki", "tini", "danna paola", "belinda", "thal\xc3\xad" "a",
        "paulina rubio", "gloria trevi", "alejandro fern\xc3\xa1ndez", "vicente fern\xc3\xa1ndez", "los tigres", "intocable",
        "los bukis", "selena", "carlos vives", "fonseca", "morat", "sebasti\xc3\xa1n yatra", "cnco", "piso 21", "los a\xc3\xb1os",
        "porta", "kase.o", "violadores del verso", "ska-p", "skap", "los auténticos decadentes", "aterciopelados", "bersuit",
        "los enanitos", "la gusana ciega", "el gran silencio", "jaguares", "elefante", "el cuarteto de nos", "no te va gustar",
        "la vela puerca", "los redondos", "rata blanca", "attaque 77", "los piojos", "la renga", "callejeros", "los bunkers",
        "kudai", "panteón rococó", "panteon rococo", "inspector", "maldita vecindad", "sabino", "siddhartha", "little jesus",
        "carin le\xc3\xb3n", "kevin kaarl", "junior h", "fuerza regida", "eslabon armado", "xavi", "christian nodal", "c. tangana",
        "alvaro soler", "pablo albor\xc3\xa1n", "manuel turizo", "camilo", "young miko", "j\xc3\xb3venes", "kany garc\xc3\xad" "a"};
    for (const char *a : spanishArtists)
        if (has(who, a))
            return "es";
    static const char *const portugueseArtists[] = {"legi\xc3\xa3o urbana", "titãs", "tit\xc3\xa3s", "skank", "charlie brown jr",
                                                    "os paralamas", "capital inicial", "pitty", "cpm 22", "nx zero", "fresno",
                                                    "anitta", "ludmilla", "marília mendonça", "jorge & mateus", "raimundos",
                                                    "mamonas assassinas", "engenheiros do hawaii", "barão vermelho", "sepultura"};
    for (const char *a : portugueseArtists)
        if (has(who, a))
            return a == std::string("sepultura") ? "en" : "pt";
    // The title's letters and words.
    int es = 0, pt = 0, en = 0;
    for (const char *k : {"\xc3\xb1", "\xc2\xbf", "\xc2\xa1"}) // ñ ¿ ¡
        if (has(text, k))
            es += 3;
    for (const char *k : {"\xc3\xa3", "\xc3\xb5", "\xc3\xa7", "\xc3\xaa"}) // ã õ ç ê
        if (has(text, k))
            pt += 3;
    for (const char *k : {"\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb3", "\xc3\xba"}) // á é í ó ú
        if (has(text, k))
            es += 1, pt += 1;
    for (const char *k : {" el ", " la ", " los ", " las ", " de ", " que ", " amor", " mi ", " tu ", " y ", " por ", " con ",
                          " para ", " te ", " vida", " sin ", " una ", " un ", " del ", " coraz", " quiero", " eres ", " noche",
                          " cuando", " como ", " todo", " nada", " qu\xc3\xa9", " d\xc3\xb3nde", " s\xc3\xad", " est", " ella",
                          " nunca", " siempre", " beso", " baila", " perr", " gata", " bebé", " bebe ", " mami", " papi", " loco",
                          " loca", " vez ", " aqu", " ahora", " hoy ", " sola", " solo ", " tus ", " mis "})
        if (has(text, k))
            es += 2;
    for (const char *k : {" n\xc3\xa3o", " voc\xc3\xaa", " meu ", " minha", " cora\xc3\xa7", " eu ", " do ", " da ", " com ", " sem ",
                          " pra ", " uma ", " tudo", " saudade", " ningu\xc3\xa9m"})
        if (has(text, k))
            pt += 2;
    for (const char *k : {" the ", " you", " love", " my ", " of ", " and ", " in ", " to ", " i ", " i'm", "n't", " your",
                          " me ", " it ", " we ", " all ", " on ", " night", " heart", " baby", " girl", " boy", " this",
                          " that", " be ", " is ", " what", " for ", " with", " down", " up ", " go ", " no "})
        if (has(text, k))
            en += 2;
    if (es > en && es >= pt && es > 0)
        return "es";
    if (pt > en && pt > es)
        return "pt";
    if (en > 0)
        return "en";
    // No clue in the words: plain ASCII titles are mostly English in a Clone Hero library.
    for (unsigned char c : text)
        if (c >= 0x80)
            return "other";
    return "en";
}

uint64_t folderSignature(const FolderFiles &files) {
    auto names = files.lowered;
    std::sort(names.begin(), names.end());
    uint64_t h = 1469598103934665603ull; // FNV-1a
    for (const auto &n : names) {
        for (unsigned char c : n)
            h = (h ^ c) * 1099511628211ull;
        h = (h ^ '\n') * 1099511628211ull;
    }
    return h;
}

std::vector<LibraryEntry> scanLibrary(const fs::path &root, const std::vector<LibraryEntry> &known,
                                      const ScanProgress &progress, const std::atomic<bool> *cancel) {
    std::unordered_map<std::string, const LibraryEntry *> byFolder;
    for (const auto &e : known)
        byFolder[e.folder.string()] = &e;
    auto folders = findSongs(root);
    std::vector<LibraryEntry> out;
    out.reserve(folders.size());
    for (const auto &files : folders) {
        if (cancel && *cancel)
            break;
        LibraryEntry e;
        e.folder = files.folder;
        e.signature = folderSignature(files);
        const auto hit = byFolder.find(e.folder.string());
        if (hit != byFolder.end() && hit->second->signature == e.signature)
            e = *hit->second;
        else {
            auto brief = peekSong(files);
            e.name = std::move(brief.name), e.artist = std::move(brief.artist), e.error = std::move(brief.error);
            e.genre = std::move(brief.genre), e.intensity = brief.intensity;
            e.language = guessLanguage(e.name, e.artist, e.genre, brief.language);
        }
        out.push_back(std::move(e));
        if (progress)
            progress(out.size(), folders.size(), out.back().name);
    }
    return out;
}

namespace {
constexpr const char *magic = "switch-hero library 2"; // 2: genre, language and intensity
// One entry per line, fields split by tabs: tabs and line breaks inside a
// field would break that, so they become spaces (titles never need them).
std::string field(std::string s) {
    std::replace_if(s.begin(), s.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
    return s;
}
} // namespace

std::vector<LibraryEntry> loadLibraryCache(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    std::string line;
    if (!std::getline(in, line) || line != magic)
        return {};
    std::vector<LibraryEntry> out;
    while (std::getline(in, line)) {
        std::vector<std::string> parts;
        std::istringstream fields(line);
        for (std::string p; std::getline(fields, p, '\t');)
            parts.push_back(p);
        if (line.size() && line.back() == '\t')
            parts.push_back({}); // an empty last field
        if (parts.size() != 8 || parts[1].empty())
            return {}; // damaged: rescan rather than trust any of it
        LibraryEntry e;
        try {
            e.signature = std::stoull(parts[0], nullptr, 16);
        } catch (const std::exception &) {
            return {};
        }
        e.folder = parts[1], e.name = parts[2], e.artist = parts[3], e.error = parts[4];
        e.genre = parts[5], e.language = parts[6];
        try {
            e.intensity = std::stoi(parts[7]);
        } catch (const std::exception &) {
            return {};
        }
        out.push_back(std::move(e));
    }
    return out;
}

void saveLibraryCache(const fs::path &file, const std::vector<LibraryEntry> &entries) {
    // Written beside the old one and swapped in, so a crash or a pulled SD
    // card mid-write leaves the previous cache rather than half of one.
    fs::path temp = file;
    temp += ".part";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::runtime_error("Cannot save the song list: " + file.string());
        out << magic << '\n';
        for (const auto &e : entries) {
            std::ostringstream sig;
            sig << std::hex << e.signature;
            out << sig.str() << '\t' << field(e.folder.string()) << '\t' << field(e.name) << '\t' << field(e.artist)
                << '\t' << field(e.error) << '\t' << field(e.genre) << '\t' << field(e.language) << '\t' << e.intensity << '\n';
        }
        if (!out)
            throw std::runtime_error("Cannot save the song list: " + file.string());
    }
    std::error_code ec;
    fs::remove(file, ec); // rename cannot replace a file on every platform
    fs::rename(temp, file);
}
} // namespace fret
