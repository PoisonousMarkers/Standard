#pragma once
// The story without a screen: the pages of Morrow's register that you bring home, the notes people leave you, what
// the town says, and the last sheet. All words are in assets/data/story.json and townspeople.json; the contracts that
// carry it are in market.json.
#include "Home.h"
#include "Town.h"
#include <map>
#include <optional>
#include <set>

namespace wl {

class Story;

// "act 2, not read boat": what has to be so. Empty: always.
class When {
public:
    // On a mistake `error` says what is wrong, and nothing changes. What it names is checked by StoryData.
    bool parse(const std::string& text, std::string* error = nullptr);
    bool holds(const Story& s) const;

    struct Term {
        enum class Is { Act, Pages, Read, Raids, Contracts, Done, Morale, Workshop, Signed } is = Is::Act;
        std::string name; // of a page, a contract, a workshop or an ending
        int least = 0;
        bool no = false;
    };
    std::vector<Term> terms;
};

struct StoryHand {
    std::string id, name, font; // a file in assets/fonts
    float size = 28.0f;         // units: hands differ in how large they come out
    u32 ink = 0x202020;
    bool pencil = false; // fainter and stronger by turns
};

// A piece of what stands on a sheet.
struct StoryPart {
    enum class Is { Text, Row, Pen, Stamp, Head, Rule } is = Is::Text;
    std::string text;
    std::array<std::string, 5> row; // number, item, how many, where, remark
    std::string by;                 // Pen: whose
};

struct StorySheet {
    enum class Paper { Register, Memo, Log, Hand };
    enum class Torn { No, Foot, Top }; // which edge has been torn off
    std::string id, title, from; // from: "Works 3, sheet 14"; empty on a note
    std::string by;              // whose hand all of it is in; empty: it is typed
    int act = 0;                 // of a page. 0: a note
    Paper paper = Paper::Memo;
    Torn torn = Torn::No;
    float wide = 1.0f;           // the share of the width: less for a slip, which is only as high as its words
    std::string heading;         // another list than the register
    std::vector<std::string> columns; // and what it has in its columns; empty: those of the register
    When when;                   // a note's
    std::vector<StoryPart> body;
};

struct StoryEnding {
    struct Step {
        std::string text;
        When when;
    };
    std::string id, line, button, gains, costs, picture; // line: what stands on the sheet
    std::vector<Step> steps;
    std::array<std::string, 6> last; // the last line of the register, from its number to its owner
};

struct Townsperson {
    struct Line {
        std::string text;
        When since;
        std::optional<When> until;
    };
    std::string id, name, about;
    std::vector<Line> lines;
};

struct StoryData {
    std::vector<std::string> acts; // their names
    std::vector<StoryHand> hands;
    std::vector<StorySheet> pages, notes;
    struct Form {
        std::string title, from, head, ask, about;
    } form;
    std::vector<StoryEnding> endings;
    std::vector<Townsperson> people;

    const StorySheet* sheet(const std::string& id) const; // a page or a note
    const StoryHand* hand(const std::string& id) const;
    const StoryEnding* ending(const std::string& id) const;
    const Townsperson* person(const std::string& id) const;
    int pagesUpTo(int act) const;

    // `town` has to know every contract and workshop that is named. On a mistake everything stays as it was.
    bool parse(const std::string& story, const std::string& people, const TownData& town, std::string* error = nullptr);
    bool load(const TownData& town, std::string* error = nullptr); // from the assets
};

class Story {
public:
    static constexpr const char* kPage = "ledger_page"; // of items.json

    // All have to outlive it. `data` may change while the game runs; call fit() after that.
    Story(const StoryData& data, Town& town, Holdings& holdings) : m_data(data), m_town(town), m_holdings(holdings) {}

    // Reads what there is to read: each ledger page in the storage becomes the next page of the acts that are open,
    // and notes come whose time it is. Gives how many sheets are new. Call it whenever something has happened at home.
    int collect();
    void fit(); // drops what the data no longer knows

    const std::vector<std::string>& sheets() const { return m_sheets; } // on your table, in the order they came
    int pages() const;                 // of them, those of the register
    int waiting() const;               // pages in the storage that can't be read before the next act
    bool unread(const std::string& id) const { return m_unread.count(id) > 0; }
    int unread() const { return static_cast<int>(m_unread.size()); }
    bool hasRead(const std::string& id) const;
    void read(const std::string& id);

    int act() const { return m_town.act(); } // 1 to 3; 4: the last sheet lies on the table
    bool canSign() const { return act() > static_cast<int>(m_data.acts.size()); }
    const std::string& signedAs() const { return m_signed; } // an ending; empty: not yet
    bool seen(const std::string& ending) const { return m_seen.count(ending) > 0; }
    bool sign(const std::string& ending);
    std::vector<std::string> steps(const StoryEnding& e) const; // those that hold

    // What somebody in town may say now, the newest last. The town asks for one with say().
    std::vector<std::string> lines(const std::string& person) const;
    std::string say(const std::string& person); // one after another; the newest first. Empty: nobody of that name

    std::string fill(const std::string& text) const; // {raids}
    const StoryData& data() const { return m_data; }
    const Town& town() const { return m_town; }

    void start(); // a new game
    Json save() const;
    bool load(const Json& j, std::string* error = nullptr); // null: a game from before there was a story

private:
    const StoryData& m_data;
    Town& m_town;
    Holdings& m_holdings;
    std::vector<std::string> m_sheets;
    std::set<std::string> m_unread, m_seen;
    std::string m_signed;
    std::map<std::string, std::pair<std::string, size_t>> m_said; // by person: the newest line then, and how many since
};

HomeFile::Section storySection(Story& story);

} // namespace wl
