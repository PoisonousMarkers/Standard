#pragma once
// A boolean expression over a GameState, written as text so it can be typed in
// the editor and stored in data files:
//
//   ""                                  always true
//   "seq >= 3"
//   "met_wick && !door_barred"
//   "has(papers) || selected(lantern_lit)"
//   "(seq == 9 || rung_out) && clock_min < 360"
//
// Grammar (C-like precedence):  expr := or
//   or   := and ('||' and)*            and := not ('&&' not)*
//   not  := '!' not | cmp              cmp := sum (('=='|'!='|'<'|'<='|'>'|'>=') sum)?
//   sum  := unary (('+'|'-') unary)*   unary := '-' unary | primary
//   primary := INT | FLAG | 'has(' ITEM ')' | 'selected(' ITEM ')' | 'true' | 'false' | '(' expr ')'
// FLAG / ITEM are [A-Za-z_][A-Za-z0-9_:.]*. A flag's value is GameState::get(flag);
// as a boolean any non-zero value is true. "selected(x)" is true when x is the
// selected inventory item; "selected()" is true when nothing is selected.
#include <memory>
#include <string>
#include <vector>

namespace sd {

class GameState;

class Condition {
public:
    Condition() = default;                 // empty: always true
    Condition(std::string source);         // parses; check valid() / error()
    Condition& operator=(std::string source);

    bool eval(const GameState& state) const; // an invalid condition is false

    const std::string& source() const { return m_source; }
    bool empty() const { return m_source.find_first_not_of(" \t\r\n") == std::string::npos; }
    bool valid() const { return m_error.empty(); }
    const std::string& error() const { return m_error; } // "" or e.g. "col 7: expected ')'"

    // Flags and items the expression reads (for the editor's autocompletion and lint).
    std::vector<std::string> flagsUsed() const;
    std::vector<std::string> itemsUsed() const;

    struct Node; // parsed tree, shared so Conditions copy cheaply

private:
    std::string m_source;
    std::string m_error;
    std::shared_ptr<const Node> m_root;
};

} // namespace sd
