#include "Story.h"
#include <algorithm>
#include <stdexcept>

namespace wl {

namespace {
template <typename T> const T* byId(const std::vector<T>& all, const std::string& id) {
    const auto it = std::find_if(all.begin(), all.end(), [&](const T& t) { return t.id == id; });
    return it == all.end() ? nullptr : &*it;
}
std::string trimmed(const std::string& s) {
    const size_t from = s.find_first_not_of(' '), to = s.find_last_not_of(' ');
    return from == std::string::npos ? "" : s.substr(from, to - from + 1);
}
[[noreturn]] void wrong(const std::string& what) { throw std::runtime_error(what); }
void only(const Json& j, const std::string& where, std::initializer_list<const char*> known) {
    if (!j.is_object()) wrong(where + " is not a list of names and values");
    for (const auto& [key, value] : j.items())
        if (std::none_of(known.begin(), known.end(), [&](const char* k) { return key == k; })) wrong(where + ": \"" + key + "\" means nothing here");
}
} // namespace

// --- When -------------------------------------------------------------------------------------

bool When::parse(const std::string& text, std::string* error) {
    std::vector<Term> out;
    size_t from = 0;
    while (from < text.size()) {
        const size_t comma = std::min(text.find(',', from), text.size());
        std::string t = trimmed(text.substr(from, comma - from));
        from = comma + 1;
        Term term;
        if (t.starts_with("not ")) term.no = true, t = trimmed(t.substr(4));
        const size_t space = t.find(' ');
        const std::string word = t.substr(0, space), rest = space == std::string::npos ? "" : trimmed(t.substr(space + 1));
        static const std::map<std::string, Term::Is> kWords = {{"act", Term::Is::Act}, {"pages", Term::Is::Pages}, {"read", Term::Is::Read}, {"raids", Term::Is::Raids},
                                                               {"contracts", Term::Is::Contracts}, {"done", Term::Is::Done}, {"morale", Term::Is::Morale}, {"signed", Term::Is::Signed}};
        const auto known = kWords.find(word);
        term.is = known == kWords.end() ? Term::Is::Workshop : known->second;
        const bool named = term.is == Term::Is::Read || term.is == Term::Is::Done || term.is == Term::Is::Signed;
        if (named) term.name = rest;
        else {
            if (term.is == Term::Is::Workshop) term.name = word;
            const bool number = !rest.empty() && rest.size() < 7 && rest.find_first_not_of("0123456789") == std::string::npos;
            if (number) term.least = std::stoi(rest);
        }
        if (rest.empty() || (!named && term.least <= 0)) {
            if (error) *error = "\"" + t + "\" is no condition";
            return false;
        }
        out.push_back(std::move(term));
    }
    terms = std::move(out);
    return true;
}

bool When::holds(const Story& s) const {
    const Town& town = s.town();
    return std::all_of(terms.begin(), terms.end(), [&](const Term& t) {
        bool is = false;
        switch (t.is) {
        case Term::Is::Act: is = s.act() >= t.least; break;
        case Term::Is::Pages: is = s.pages() >= t.least; break;
        case Term::Is::Read: is = s.hasRead(t.name); break;
        case Term::Is::Raids: is = town.raids() >= t.least; break;
        case Term::Is::Contracts: is = town.contractsDone() >= t.least; break;
        case Term::Is::Done: is = town.hasDone(t.name); break;
        case Term::Is::Morale: is = town.morale() >= t.least; break;
        case Term::Is::Workshop: is = town.level(t.name) >= t.least; break;
        case Term::Is::Signed: is = s.signedAs() == t.name; break;
        }
        return is != t.no;
    });
}

// --- The files --------------------------------------------------------------------------------

const StorySheet* StoryData::sheet(const std::string& id) const {
    const StorySheet* s = byId(pages, id);
    return s ? s : byId(notes, id);
}
const StoryHand* StoryData::hand(const std::string& id) const { return byId(hands, id); }
const StoryEnding* StoryData::ending(const std::string& id) const { return byId(endings, id); }
const Townsperson* StoryData::person(const std::string& id) const { return byId(people, id); }
int StoryData::pagesUpTo(int act) const {
    return static_cast<int>(std::count_if(pages.begin(), pages.end(), [&](const StorySheet& s) { return s.act <= act; }));
}

namespace {
struct Reader {
    StoryData out;
    const TownData& town;
    std::string at = "the file";

    std::vector<std::pair<std::string, When>> conditions; // all, to be checked when everything is there
    When when(const Json& j, const char* key) {
        When w;
        if (std::string why; !w.parse(j.value(key, std::string()), &why)) wrong(at + ": " + why);
        conditions.push_back({at, w});
        return w;
    }
    // Words in curly brackets that Story::fill doesn't know would be seen by the player.
    std::string text(const Json& j) {
        std::string s = j.get<std::string>(), rest = s;
        for (size_t i; (i = rest.find("{raids}")) != std::string::npos;) rest.erase(i, 7);
        if (rest.find_first_of("{}") != std::string::npos) wrong(at + ": \"" + s + "\" has a word in curly brackets that is none");
        return s;
    }
    std::string hand(const std::string& id) {
        if (!id.empty() && !out.hand(id)) wrong(at + ": there is no hand \"" + id + "\"");
        return id;
    }
    std::vector<StoryPart> body(const Json& j, const std::string& by) {
        std::vector<StoryPart> parts;
        for (const Json& b : j) {
            StoryPart p;
            if (b.is_string()) p.text = text(b);
            else {
                only(b, at, {"row", "pen", "by", "stamp", "head", "rule"});
                if (b.contains("row")) {
                    p.is = StoryPart::Is::Row;
                    if (b["row"].size() != p.row.size()) wrong(at + ": a row has five parts");
                    for (size_t i = 0; i < p.row.size(); ++i) p.row[i] = text(b["row"][i]);
                } else if (b.contains("pen")) {
                    p.is = StoryPart::Is::Pen;
                    p.text = text(b["pen"]);
                    p.by = hand(b.value("by", by));
                    if (p.by.empty()) wrong(at + ": nobody wrote \"" + p.text + "\"");
                } else if (b.contains("stamp")) p.is = StoryPart::Is::Stamp, p.text = text(b["stamp"]);
                else if (b.contains("head")) p.is = StoryPart::Is::Head, p.text = text(b["head"]);
                else if (b.contains("rule")) p.is = StoryPart::Is::Rule;
                else wrong(at + ": an empty part");
            }
            parts.push_back(std::move(p));
        }
        if (parts.empty()) wrong(at + " has nothing on it");
        return parts;
    }
    void sheet(const Json& j, bool page) {
        StorySheet s;
        s.id = j.at("id").get<std::string>();
        at = page ? "page " + s.id : "note " + s.id;
        if (s.id.empty() || out.sheet(s.id)) wrong(at + " has no id of its own");
        if (page) only(j, at, {"id", "act", "title", "from", "paper", "torn", "wide", "heading", "columns", "by", "body"});
        else only(j, at, {"id", "by", "title", "when", "wide", "body"});
        s.title = j.at("title").get<std::string>();
        s.by = hand(j.value("by", std::string()));
        if (page) {
            s.from = j.at("from").get<std::string>();
            s.act = j.at("act").get<int>();
            if (s.act < 1 || s.act > static_cast<int>(out.acts.size())) wrong(at + ": there is no act " + std::to_string(s.act));
            if (!out.pages.empty() && s.act < out.pages.back().act) wrong(at + " stands after a page of a later act");
            static const std::map<std::string, StorySheet::Paper> kPapers = {{"register", StorySheet::Paper::Register}, {"memo", StorySheet::Paper::Memo}, {"log", StorySheet::Paper::Log}, {"hand", StorySheet::Paper::Hand}};
            const auto paper = kPapers.find(j.at("paper").get<std::string>());
            if (paper == kPapers.end()) wrong(at + ": there is no such paper");
            s.paper = paper->second;
            if (const std::string torn = j.value("torn", std::string()); torn == "foot") s.torn = StorySheet::Torn::Foot;
            else if (torn == "top") s.torn = StorySheet::Torn::Top;
            else if (!torn.empty()) wrong(at + ": \"torn\" is \"foot\" or \"top\"");
        } else {
            s.paper = StorySheet::Paper::Hand;
            s.when = when(j, "when");
        }
        s.wide = j.value("wide", 1.0f);
        if (s.wide < 0.4f || s.wide > 1.0f) wrong(at + ": \"wide\" lies between 0.4 and 1");
        s.heading = j.value("heading", std::string());
        s.columns = j.value("columns", std::vector<std::string>());
        if (!s.columns.empty() && s.columns.size() != 5) wrong(at + ": a list has five columns");
        if (s.by.empty() && s.paper == StorySheet::Paper::Hand) wrong(at + ": whose hand is it?");
        s.body = body(j.at("body"), s.by);
        (page ? out.pages : out.notes).push_back(std::move(s));
    }
    void story(const Json& j) {
        only(j, "the file", {"acts", "hands", "pages", "notes", "form", "endings"});
        for (const Json& a : j.at("acts")) out.acts.push_back(a.at("name").get<std::string>());
        for (const auto& [id, h] : j.at("hands").items()) {
            at = "hand " + id;
            only(h, at, {"name", "font", "size", "ink", "pencil"});
            out.hands.push_back({id, h.at("name").get<std::string>(), h.at("font").get<std::string>(), h.value("size", 28.0f), static_cast<u32>(std::stoul(h.at("ink").get<std::string>(), nullptr, 16)), h.value("pencil", false)});
        }
        for (const Json& p : j.at("pages")) sheet(p, true);
        for (const Json& n : j.at("notes")) sheet(n, false);
        at = "the form";
        const Json& f = j.at("form");
        out.form = {f.at("title").get<std::string>(), f.at("from").get<std::string>(), f.at("head").get<std::string>(), f.at("ask").get<std::string>(), f.at("about").get<std::string>()};
        for (const Json& e : j.at("endings")) {
            StoryEnding d;
            at = "ending " + (d.id = e.at("id").get<std::string>());
            only(e, at, {"id", "line", "button", "for", "against", "picture", "steps", "last"});
            if (d.id.empty() || out.ending(d.id)) wrong(at + " has no id of its own");
            d.line = text(e.at("line")), d.button = text(e.at("button")), d.gains = text(e.at("for")), d.costs = text(e.at("against")), d.picture = e.at("picture").get<std::string>();
            for (const Json& s : e.at("steps")) d.steps.push_back(s.is_string() ? StoryEnding::Step{text(s), {}} : StoryEnding::Step{text(s.at("text")), when(s, "when")});
            if (std::none_of(d.steps.begin(), d.steps.end(), [](const StoryEnding::Step& s) { return s.when.terms.empty(); })) wrong(at + " may have nothing to tell");
            if (e.at("last").size() != d.last.size()) wrong(at + ": \"last\" has six parts");
            for (size_t i = 0; i < d.last.size(); ++i) d.last[i] = text(e["last"][i]);
            out.endings.push_back(std::move(d));
        }
        if (out.endings.empty()) wrong("the story has no ending");
    }
    void people(const Json& j) {
        for (const auto& [id, p] : j.items()) {
            Townsperson d;
            at = d.id = id;
            only(p, id, {"name", "about", "lines"});
            d.name = p.at("name").get<std::string>();
            d.about = p.value("about", std::string());
            for (const Json& l : p.at("lines")) {
                only(l, id, {"text", "since", "until"});
                Townsperson::Line line{text(l.at("text")), when(l, "since"), {}};
                if (l.contains("until")) line.until = when(l, "until");
                d.lines.push_back(std::move(line));
            }
            out.people.push_back(std::move(d));
        }
    }
    void check() {
        for (const auto& [where, w] : conditions)
            for (const When::Term& t : w.terms) {
                const bool known = t.is == When::Term::Is::Read ? out.sheet(t.name) != nullptr : t.is == When::Term::Is::Done ? town.contract(t.name) != nullptr
                                   : t.is == When::Term::Is::Workshop ? town.workshop(t.name) != nullptr : t.is == When::Term::Is::Signed ? out.ending(t.name) != nullptr : true;
                if (!known) wrong(where + " waits for \"" + t.name + "\", which is nowhere");
            }
        for (const Contract& c : town.contracts) {
            if (!c.from.empty() && !out.person(c.from)) wrong("the contract " + c.id + " is from \"" + c.from + "\", who is not in townspeople.json");
            if (c.needs.pages > static_cast<int>(out.pages.size())) wrong("the contract " + c.id + " waits for more pages than there are");
        }
        // Every act has to be reachable: with all the pages of those before it, and no more.
        for (int act = 2; act <= static_cast<int>(out.acts.size()) + 1; ++act)
            if (std::none_of(town.contracts.begin(), town.contracts.end(), [&](const Contract& c) { return c.opens == act && c.needs.act < act && c.needs.pages <= out.pagesUpTo(act - 1); })) wrong("no contract opens act " + std::to_string(act) + ", or it asks for pages that come later");
    }
};
} // namespace

bool StoryData::parse(const std::string& storyText, const std::string& peopleText, const TownData& town, std::string* error) {
    std::string file = "story.json";
    try {
        Reader r{.out = {}, .town = town};
        r.story(Json::parse(storyText, nullptr, true, true));
        file = "townspeople.json";
        r.people(Json::parse(peopleText, nullptr, true, true));
        file = "the story";
        r.check();
        *this = std::move(r.out);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = file + ": " + e.what();
        return false;
    }
}

bool StoryData::load(const TownData& town, std::string* error) {
    const auto story = assets::readText("data/story.json"), people = assets::readText("data/townspeople.json");
    if (!story || !people) {
        if (error) *error = "data/story.json or data/townspeople.json is not there";
        return false;
    }
    return parse(*story, *people, town, error);
}

// --- The story --------------------------------------------------------------------------------

int Story::pages() const {
    return static_cast<int>(std::count_if(m_sheets.begin(), m_sheets.end(), [&](const std::string& id) { const StorySheet* s = m_data.sheet(id); return s && s->act > 0; }));
}
int Story::waiting() const { return pages() < static_cast<int>(m_data.pages.size()) ? m_holdings.count(kPage) : 0; }
bool Story::hasRead(const std::string& id) const { return std::find(m_sheets.begin(), m_sheets.end(), id) != m_sheets.end() && !unread(id); }
void Story::read(const std::string& id) { m_unread.erase(id); }

int Story::collect() {
    int fresh = 0;
    const auto put = [&](const std::string& id) {
        m_sheets.push_back(id);
        m_unread.insert(id);
        ++fresh;
    };
    const auto here = [&](const std::string& id) { return std::find(m_sheets.begin(), m_sheets.end(), id) != m_sheets.end(); };
    for (const StorySheet& p : m_data.pages) {
        if (p.act > act()) break;
        if (here(p.id)) continue;
        if (!m_holdings.take(kPage, 1)) break;
        put(p.id);
    }
    m_town.tell(pages());
    for (const StorySheet& n : m_data.notes)
        if (!here(n.id) && n.when.holds(*this)) put(n.id);
    return fresh;
}

void Story::fit() {
    std::erase_if(m_sheets, [&](const std::string& id) { return !m_data.sheet(id); });
    std::erase_if(m_unread, [&](const std::string& id) { return !m_data.sheet(id); });
    std::erase_if(m_seen, [&](const std::string& id) { return !m_data.ending(id); });
    if (!m_data.ending(m_signed)) m_signed.clear();
    m_said.clear();
    m_town.tell(pages());
}

bool Story::sign(const std::string& ending) {
    if (!canSign() || !m_data.ending(ending)) return false;
    m_signed = ending;
    m_seen.insert(ending);
    return true;
}

std::vector<std::string> Story::steps(const StoryEnding& e) const {
    std::vector<std::string> out;
    for (const StoryEnding::Step& s : e.steps)
        if (s.when.holds(*this)) out.push_back(fill(s.text));
    return out;
}

std::vector<std::string> Story::lines(const std::string& person) const {
    std::vector<std::string> out;
    if (const Townsperson* p = m_data.person(person))
        for (const Townsperson::Line& l : p->lines)
            if (l.since.holds(*this) && !(l.until && l.until->holds(*this))) out.push_back(fill(l.text));
    return out;
}

std::string Story::say(const std::string& person) {
    const std::vector<std::string> all = lines(person);
    if (all.empty()) return {};
    auto& [newest, said] = m_said[person];
    if (newest != all.back()) newest = all.back(), said = 0;
    return all[all.size() - 1 - said++ % all.size()];
}

std::string Story::fill(const std::string& text) const {
    std::string out = text;
    for (size_t i; (i = out.find("{raids}")) != std::string::npos;) out.replace(i, 7, std::to_string(m_town.raids()));
    return out;
}

void Story::start() {
    m_sheets.clear();
    m_unread.clear();
    m_seen.clear();
    m_signed.clear();
    m_said.clear();
    m_town.tell(0);
    collect();
}

Json Story::save() const { return {{"version", 1}, {"sheets", m_sheets}, {"unread", m_unread}, {"signed", m_signed}, {"seen", m_seen}}; }

bool Story::load(const Json& j, std::string* error) {
    if (j.is_null()) {
        start();
        return true;
    }
    try {
        if (j.at("version") != Json(1)) wrong("it is from another version");
        const auto sheets = j.at("sheets").get<std::vector<std::string>>();
        if (std::set<std::string>(sheets.begin(), sheets.end()).size() != sheets.size()) wrong("a sheet is there twice");
        const auto unread = j.at("unread").get<std::set<std::string>>(), seen = j.at("seen").get<std::set<std::string>>();
        const auto name = j.at("signed").get<std::string>();
        for (const std::string& id : unread)
            if (std::find(sheets.begin(), sheets.end(), id) == sheets.end()) wrong(id + " is unread but not there");
        m_sheets = sheets, m_unread = unread, m_seen = seen, m_signed = name;
        fit();
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("the story's save: ") + e.what();
        return false;
    }
}

HomeFile::Section storySection(Story& story) {
    return {"story", [&story] { return story.save(); }, [&story](const Json& j, std::string* error) { return story.load(j, error); }};
}

} // namespace wl
