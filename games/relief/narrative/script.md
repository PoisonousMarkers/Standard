# RELIEF: story bible and script

Owned by the Narrative team. This is the source of truth for every word the player reads or hears.
Code and data format belong to the game team (`src/main.cpp`); audio files are named `<NODE>_<n>.wav`,
so any change to a line's text means that file is re-recorded.

**Status of each node** is marked:

- `KEEP` the line is word-for-word what is in the game now (design.md section 7). Do not re-record.
- `NEW` a node or line that does not exist yet.
- `APPEND` an existing cycle node with lines added at the end. Lines 1..n keep their files; only the new numbers are new.

No existing line has been reworded. Everything in this pass is additive.

All strings are ASCII: `...` for ellipses, `--` for dashes.

---

## 1. Story bible (internal truth, never stated in game)

The player should be able to assemble all of this. No character ever says it in a sentence.

**The Lamp.** Sallow Reach is a tidal flat that wants to be fog all the way up. The Lamp is what keeps the
house a house. It must never go out, and it has not gone out since before the causeway was stone. It drinks
pale oil, which anyone can pour. That part is chores. That part is honest.

**The keepers.** The Lamp is not enough on its own. It needs six small lights tending it, and a small light is
a person. Each keeper's lantern was lit off the Lamp and filled from the black cask. From that night the
flame burns the keeper, slowly: first the count of nights, then the name, then the body, simplest parts last.
Wick has seven parts, Tallow four, Snuff one, and three of them have nothing left but a flame on the shelf and
a heap of ash on a chair.

**The black cask.** Tallow renders it. What she renders is what is left on chairs 2 to 4 when a flame has
gone as low as it can go. The little lanterns drink only the dark, which is the keepers before them. Six
tally marks on the lid: six fillings. The seventh is cut when the player fills theirs. This is why it is
"warmer than it should be" and why Tallow says "I render it. I don't name it."

**The rule.** The house only accepts a keeper who seats themselves: every step, in order, by their own hand,
without being told. Being told voids it. So the keepers can warn, hint, "mention", but never explain. It also
means the house does not need to trap anyone. It only needs to be interesting, and to wait for somebody
thorough.

**The relief papers.** Everyone arrives at 5:40 at dusk holding papers that say ONE NIGHT, with a blank Name
and a blank Relieving. Nobody knows who sends them. Nobody has ever seen a traveller. The papers are not a lie:
the surface job really is one night, and ringing out at six really opens the door. The blank fields are the
other job.

**"Six for the door, seven for the seat."** The bell rope has seven knots. Six rings, after the clock reaches
six, is ring-out: the door unbars and the relief keeper may go. Seven rings, carrying a lit lantern, is the
other answer: it opens the floor instead.

**Lamp-names.** Keepers lose their own names to the ledger and take a lamp-word in its place. The ledger keeps
the old names next to the new ones until a keeper is far enough gone that the old name is scratched off.
The player's own name is never written anywhere: the ledger line for it is a blank. Snuff is still "E. Marsh"
in the book, struck through, which means Marsh is almost, but not entirely, gone.

**The cast.**

| Lamp-name | Was | Nights | Wants | Voice |
|---|---|---|---|---|
| WICK | Peter Lund | 212, and he keeps the count | For you to leave. He is the only one who still believes people leave. | Tired, kind, dry. Short sentences. Gets sharp when frightened, then apologises by going quiet. |
| TALLOW | Ines Koval | over 3,000, stopped counting | For the rite to work, because she is next after Snuff. Warm about it. | A cosy aunt at a stove. "Dear." Never asks, only mentions. Never cruel, which is worse. |
| SNUFF | E. Marsh | uncountable; the scratch wall in the cellar stops partway | To be relieved. Nothing else is left. | Barely there. Single words. Lowercase. Long gaps. |
| FLINT | the player | one, so far | | Only speaks in the final scene, and only Wick's three lines. |

Wick's arc across the player's game: he refuses to say your lamp-name, then says it once, flatly, at the end
("Flint."). Tallow's arc: she uses it immediately and fondly. Snuff never uses it; Snuff says "relief".

**What the twist must feel like.** The player thinks they found the secret. They did. The secret is that the
house was offering the secret, and that the dull, honest instructions they were given in the first ten seconds
were the only way out.

---

## 2. Dialogue

Node conditions use the same terms as design.md section 11. Talk lists run top to bottom; the first match
plays. Every `once` node sits above every `cycle` node, so no once-only beat is starved by a cycle. Show nodes play when the player uses that item on the NPC.

### 2.1 Wick

**Talk list**, in priority order:

| Node | Condition | Mode | Status |
|---|---|---|---|
| `W_SEATED` | `seq>=9` | cycle | KEEP |
| `W_HATCH` | `seq>=6` | once | KEEP |
| `W_LITTALK` | `seq>=5` | once | NEW |
| `W_FLINT` | `seq>=3` | once | NEW |
| `W_ANSWERED` | `seq>=1` | once | KEEP |
| `W_DAWN` | `rung_out && seq<9` | once | KEEP |
| `W_INTRO` | `!met_wick` | | KEEP |
| `W_LATE` | `seq>=6` | cycle | NEW |
| `W_MID` | `seq>=3` | cycle | NEW |
| `W_IDLE` | | cycle | KEEP |

`W_SEATED` (KEEP)
1. "That's it, then."
2. "Flint."
3. "I would have stopped you. It doesn't count if I stop you."
4. "Go down. Your chair is cold. It warms."

`W_HATCH` (KEEP)
1. "The hatch is open. I can feel the cold of it from here."
2. "My chair is down there. I have never sat in it."

`W_LATE` (NEW, cycle, seq 6 to 8, after the once nodes). He is standing in front of the Row now.
1. "I'm not guarding it. I'm only standing here."
2. "Two hundred and twelve. I'm going to keep counting."
3. "Ring out. Go home. That's all the bell is for. That's all it is for."
4. "Don't touch them. They feel it."

`W_LITTALK` (NEW, once, first talk after step 5)
1. "You're warmer. I can see it on you from across the hall."
2. "Put it out."
3. "...No. They don't go out. I'm sorry. I should have said that before you lit it."
4. "I couldn't have said that before you lit it."

`W_FLINT` (NEW, once, first talk after step 3)
1. "I heard the book write. You can hear it from anywhere in the house."
2. "I'm not going to call you that."
3. "Ring out at six."

`W_ANSWERED` (KEEP)
1. "You answered it."
2. "Why would you answer it."
3. "Somebody has made up the seventh bed. I didn't make it up."

`W_DAWN` (KEEP)
1. "Six. Door's open. Go on."
2. "Don't turn round on the causeway. Not for knocking."

`W_INTRO` (KEEP; gives `can_empty`, sets `met_wick`)
1. "You're the relief? Good."
2. "Fill the Lamp. Wind the clock. Ring out at six."
3. "Touch nothing else."

`W_MID` (NEW, cycle, seq 3 to 5, after `W_FLINT`). Replaces `W_IDLE` once the player has a lamp-name.
1. "I had a name before Wick. I kept it. Mostly."
2. "Peter. It's Peter."
3. "The rope has seven knots. Don't count them."
4. "I can't tell you anything. So I'm telling you nothing. Go home at six."

`W_IDLE` (KEEP, cycle)
1. "Pale drum. In the pantry. The pale one."
2. "Two hundred and twelve nights. I keep a count. The others stopped."
3. "If you hear knocking, it's the pipes."
4. "We don't have pipes."
5. "I can't tell you anything. It doesn't count if you're told."

**Show list** (fallback "Keep that." KEEP)

| Item | Node | Lines | Status |
|---|---|---|---|
| `papers` | `W_PAPERS` | "One night. That is what mine said." | KEEP |
| `papers` when `seq>=9` | `W_PAPERS9` | "Relieving Snuff." / "Mine says Relieving: nobody. Still." | NEW |
| `can_empty`, `can_full` | `W_CAN` | "Pale drum, then the Lamp. Then leave it alone." | KEEP |
| `charcoal` | `W_CHAR` | "She gave you that. Of course she did." | KEEP |
| `lantern_unlit` | `W_UNLIT` | "Where did you -- that was under a blanket." / "Put it back. Make the bed over it. Ring out at six." | KEEP |
| `lantern_named`, `_pale`, `_dark` | `W_NAMED` | "Flint. Who told you Flint?" / "Nobody tells. That's the rule." / "Leave it cold. A cold lantern is only brass." | KEEP |
| `lantern_lit` | `W_LIT` | "It took." / "They were all lit off the big one. Every one of us." / "Them. Every one of them." | KEEP |
| `snuff_tag` | `W_TAG` | "It gave you its tag." / "Put it back." / "No. You can't, can you." | KEEP |
| `snuff_lantern` | `W_SNUFFL` | "Don't hold that up to me." / "That is all of it. That is the whole of Snuff, in there." | KEEP |

Note on `W_SNUFFL`: "Don't hold that up to me" is half a joke the player only gets later. Wick knows that one
day somebody will carry his lantern down like this.

Post-ending title line (design.md 9, nice-to-have, KEEP): "There was one before you called Flint. Thorough."
Node id for audio: `W_TITLE`.

### 2.2 Tallow

**Talk list**, in priority order:

| Node | Condition | Mode | Status |
|---|---|---|---|
| `T_SEATED` | `seq>=9` | cycle | KEEP |
| `T_HATCH` | `seq>=6` | once | NEW |
| `T_LITTALK` | `seq>=5` | once | NEW |
| `T_FLINT` | `seq>=3` | once | NEW |
| `T_ANSWERED` | `seq>=1` | once | KEEP |
| `T_DAWN` | `rung_out && seq<9` | once | KEEP |
| `T_INTRO` | `!met_tallow` | | KEEP |
| `T_LATE` | `seq>=5` | cycle | NEW |
| `T_MID` | `seq>=3` | cycle | NEW |
| `T_IDLE` | | cycle | APPEND |

`T_SEATED` (KEEP)
1. "There. Doesn't that sit better."
2. "Snuff has been so tired, dear."
3. "I'm oldest now. Somebody will be thorough for me. Somebody always is."

`T_HATCH` (NEW, once, first talk after step 6)
1. "There's the draught. Somebody rang the long way round."
2. "Snuff will want to see you. Snuff hasn't had company since before the causeway was stone."
3. "It's dark for company. Take your light."

`T_LITTALK` (NEW, once, first talk after step 5)
1. "I can smell it on you. Black burns sweet, doesn't it."
2. "Wick never could stand the smell. He holds his breath when he passes the Row."

`T_FLINT` (NEW, once, first talk after step 3)
1. "There you are, Flint."
2. "I heard the book. Sounds like a cat at a door, doesn't it."
3. "I always liked Flint. Hard little name. Makes sparks."

`T_ANSWERED` (KEEP)
1. "Did you knock back? Oh, you did. I felt it in the pots."
2. "That's manners."
3. "The dormitory's through the hall, dear, if you're tired. You will be tired."

`T_DAWN` (KEEP)
1. "Six already. You could go. Most do."
2. "Most."

`T_INTRO` (KEEP; sets `met_tallow`)
1. "Relief. They do keep sending relief."
2. "It knocks in threes, you'll notice. Nobody answers."
3. "It would be rude to answer, wouldn't it."
4. "Nobody's used Flint. I only mention it."

`T_LATE` (NEW, cycle, seq 5 to 8, after the once nodes)
1. "Seven knots on that rope. Somebody tied the last one dark."
2. "Six is for the door, dear. I only mention it."
3. "I'll be next, you know. After Snuff."
4. "Somebody will have to be kind to me too."

`T_MID` (NEW, cycle, seq 3 to 4)
1. "The big Lamp drinks pale. The little ones are fussy."
2. "Six marks on the black cask. I keep the tally. I'm good with tallies."
3. "I can't tell you a thing. It doesn't count if I tell you."

`T_IDLE` (APPEND, cycle). Lines 1 to 4 KEEP; line 5 NEW.
1. "It's not for you, dear. It's not soup."
2. "Wick still counts his nights. Sweet. I stopped at three thousand."
3. "I can't tell you a thing. It doesn't count if I tell you."
4. "It knocks in threes. Nobody answers."
5. "Wick says it's the pipes. Bless him." (NEW)

**Show list** (fallback "That's yours, dear." KEEP)

| Item | Node | Lines | Status |
|---|---|---|---|
| `papers` | `T_PAPERS` | "One night. Yes. They all say one." | KEEP |
| `papers` when `seq>=9` | `T_PAPERS9` | "Keeper. Oh, that's lovely. Somebody frame that." | NEW |
| `can_empty`, `can_full` | `T_CAN` | "Pale drum for the big one. Not the black. The black isn't for the Lamp." | KEEP |
| `charcoal` | `T_CHAR` | "Writes lovely, charcoal." / "The book's got a line spare. I only mention it." | NEW |
| `lantern_unlit` | `T_UNLIT` | "Blank tag. Poor thing doesn't know who it is." / "Wick won't lend his pen. Stove's full of charcoal, though." / "Charcoal writes." | KEEP (gives `charcoal`) |
| `lantern_named`, `lantern_pale` | `T_NAMED` | "Flint. Suits." / "The big Lamp drinks pale. The little ones never would." / "Don't ask what's in the black cask. I render it. I don't name it." | KEEP |
| `lantern_dark` | `T_DARK` | "Heavy, isn't it. For what it is." / "They were all lit the same place, dear." | KEEP |
| `lantern_lit` | `T_LIT` | "Look at you. All lit up." / "Wick rings six and thinks that's all the bell knows." / "Six is for the door, dear." | KEEP |
| `snuff_tag` | `T_TAG` | "Oh, it let go. Good for Snuff." / "Nothing leaves the Row without its tag. I tried once." / "I used to have two of these." (arm lifts) | KEEP |
| `snuff_lantern` | `T_SNUFFL` | "Careful. That's a person, more or less." / "Less." | KEEP |

`T_CHAR` only fires when the player shows the charcoal; it exists for players who got the charcoal and
then stalled. It should not play at `seq>=3` (the charcoal is consumed by then anyway).

### 2.3 Snuff

| Node | Condition | Lines | Status |
|---|---|---|---|
| `S_FIRST` | `seq==6 && has(lantern_lit)` | "...relief." / "...six. always six." / "...take. mine." | KEEP |
| `S_NOTYET` | show `snuff_lantern`, `seq==8` | "...not yet. six. always six." | KEEP |
| `S_RELIEVED` | show `snuff_lantern`, `seq==9` | "...relieved." | KEEP |
| `S_WAIT` | `seq>=7`, cycle | "...tired." / "...count them." / "...six." / "...marsh." (NEW) / "...was. marsh." (NEW) | APPEND |
| fallback | any other item | "..." | KEEP (no audio, or a breath) |

The two appended `S_WAIT` lines are the only time the player hears Snuff's own name. They should land only
after the player has cycled the first three, which is how a cycle works anyway.

### 2.4 Flint (ending B)

`F_END` (KEEP, auto-advancing, speaker FLINT `#FFD9A0`)
1. "You're the relief? Good."
2. "Fill the Lamp. Wind the clock. Ring out at six."
3. "Touch nothing else."

Voice direction: the same words as Wick, but delivered the way Wick delivers them, as if the player has
learned the job. Not menacing. Tired, kind, dry. That is what makes it land.

---

## 3. Reading panels (KEEP unless marked)

`p_note`
```
RELIEF KEEPER --

Fill the Lamp.
Wind the clock.
Ring out at six.
Touch nothing else.

-- W.          (seq>=9: -- F.)
```

`p_papers` (item examine)
```
SALLOW REACH WAYHOUSE
RELIEF KEEPER -- ONE NIGHT

Name: ________          (seq>=3: FLINT)
Relieving: ________
```
At `seq>=9`:
```
SALLOW REACH WAYHOUSE
KEEPER

Name: FLINT
Relieving: SNUFF
```

`p_ledger` (`seq<3`)
```
KEEPERS OF THE LAMP AT SALLOW REACH

E. Marsh  ->  SNUFF        (E. Marsh struck through)
(scratched out)
(scratched out)
(scratched out)
Ines Koval  ->  TALLOW
Peter Lund  ->  WICK

```

`p_ledger_named` (`seq>=3`): same, last row `________  ->  FLINT`, margin: "Six for the door. Seven for the seat."

Note for the game team: the player's own name stays a blank line forever. That is deliberate. Do not
let the player type a name.

---

## 4. Look lines

One unattributed line, fades after 3 s. They describe; they never instruct. KEEP lines are already in the
game. NEW lines are proposals for objects that currently play only `tap`; wire any you like, skip any you
don't. None of them is needed to finish the game.

| Target | Condition | Line | Status |
|---|---|---|---|
| bed 1 | | "SNUFF. The dust is undisturbed." | KEEP |
| beds 2 to 4 | | "The name is scratched off. The dust is undisturbed." | KEEP |
| bed 5 | | "TALLOW. The dust is undisturbed." | KEEP |
| bed 6 | | "WICK. The dust is undisturbed." | KEEP |
| bed 7 | `seq==0` | "A bare frame. No mattress." | KEEP |
| bed 7 | `seq>=2` | "Made up. Turned down. The pillow has a dent in it the shape of your head." | NEW |
| coat hooks | `seq<9` / `seq>=9` | "Seven hooks. Six coats. They are all the same coat." / "Seven hooks. Seven coats." | KEEP |
| pot | | "It is not soup." | KEEP |
| ledger + unlit lantern | `seq<3` | "The tag is blank. The line is blank." | KEEP |
| chairs 2 to 4 | | "A tag in the ash. The name has been scratched off." | KEEP |
| chair 5 / chair 6 | | "TALLOW. Nobody has sat here yet." / "WICK. Nobody has sat here yet." | KEEP |
| chair 7 | `seq<10` | "No dust. It is the only thing in the house without dust." | KEEP |
| stove | | "Banked low. It has never been allowed to go out." | NEW |
| pale drum, empty-handed | | "PALE, stencilled. Nearly worn away." | NEW |
| black cask, empty-handed | `seq<4` | "Six tally marks on the lid, cut years apart." | NEW (instead of `clunk` when empty-handed; keep `clunk` for wrong items) |
| black cask, empty-handed | `seq>=4` | "Seven tally marks. The last one is fresh." | NEW |
| the Lamp, empty-handed | `!lamp_fed` | "Warm. The only warm thing in the house." | NEW |
| the Lamp, empty-handed | `lamp_fed` | "It drinks. You can hear it drink." | NEW |
| Lamp Room windows | | "Fog. Far out on the flat there might be a light. Then there isn't." | NEW |
| porch post lamp | | "It lights the causeway for nobody." | NEW |
| clock | `seq>=9` (with the `clunk`) | "Twenty to six." | NEW |
| bell rope, empty-handed look on first hover? | | (none: the bell must stay a pure experiment) | |
| well cover | | "It does not lift. It is warm underneath." | NEW (with the existing `clunk`) |
| cellar scratch wall | | "Tally marks. Thousands. They stop partway along the wall." | NEW (if the wall is built) |
| ladder | `seq>=10` (with the `clunk`) | "The hatch is shut. You can hear the fog against the door upstairs." | NEW |

---

## 5. Item examine text (F) (all KEEP)

| Item | Text |
|---|---|
| `papers` | see `p_papers` |
| `can_empty` | "An oil can. Empty. Dented." |
| `can_full` | "Pale oil. It smells of nothing." |
| `charcoal` | "Charcoal from the stove. Still warm." |
| `lantern_unlit` | "A small lantern. Cold. The brass tag is blank." |
| `lantern_named` | "A small lantern. Cold. The tag says FLINT." |
| `lantern_pale` | "Full of pale oil. The wick will not take it." |
| `lantern_dark` | "Full of something dark. It is warmer than it should be." |
| `lantern_lit` | "It burns without flickering. You feel slightly less cold. Slightly less." |
| `snuff_tag` | "SNUFF. It pulls, very gently, toward the stair." |
| `snuff_lantern` | "The flame is the size of a seed. It leans away from you." |

---

## 6. The rite: where each clue lives

Every step has at least two independent clues, and no clue is an instruction. If a playtester stalls, add
lines to the speaker's cycle; never add a prompt.

| # | Step | Clues the player can find (who / where) |
|---|---|---|
| 1 | Answer the knock (hit the hatch 3 times) | Knocks come in threes (sound). Tallow `T_INTRO` 2-3, `T_IDLE` 4. Wick `W_IDLE` 3-4 (the pipes joke tells the player it is not pipes). |
| 2 | Find your bed | Wick `W_ANSWERED` 3. Tallow `T_ANSWERED` 3. Bed 7 is the one clean bed among six dusty ones. Dust look lines on beds 1-6. |
| 3 | Take a name | Blank tag (examine). Ledger's blank last line. Tallow `T_INTRO` 4 (Flint), `T_UNLIT` (gives charcoal: "Charcoal writes"), `T_CHAR` ("a line spare"). |
| 4 | Fill it from the black cask | Tallow `T_NAMED` 2 ("the little ones never would" drink pale), `T_MID` 1-2, `T_CAN` ("the black isn't for the Lamp", implying it is for something). Cask look: six tally marks = six lanterns. |
| 5 | Light it from the Lamp | Wick `W_LIT` only after the fact, so the before-clues are: Row flames are the Lamp's colour; Tallow `T_DARK` 2 ("lit the same place"); the Lamp is the only flame in the house you can reach. |
| 6 | Ring seven, carrying the light | Ledger margin. Seven knots, the last dark. Tallow `T_LIT` 2-3, `T_LATE` 1-2. Wick `W_MID` 3 ("don't count them"), `W_LATE` 3. Bell pulls get louder with the lit lantern (sound). |
| 7 | Go down, talk to Snuff | The open hatch (sound and sight). Wick `W_HATCH`. Tallow `T_HATCH`. |
| 8 | Take Snuff off the Row | Snuff's tag examine ("toward the stair", pointing up to the hall). Tallow `T_TAG` 2. Row lantern 1 is the only one with a SNUFF tag. Wick `W_TAG` ("Put it back"). |
| 9 | Take your place | The empty seventh place on the Row. Snuff `S_FIRST` 2, `S_NOTYET`, `S_WAIT` 3 ("six", "always six": the Row must be six). |
| 10 | Relieve Snuff | Snuff `S_NOTYET` ("not yet" implies yes, later). You are holding Snuff's lantern. Nothing else in the house responds. |
| 11 | Sit | Chair 7 is the only lit thing and the only clean thing. The ladder is shut. Wick `W_SEATED` 4 (before the cellar: "Your chair is cold. It warms."). |

---

## 7. Foreshadowing audit (design.md section 3)

| # | Item | Text that carries it |
|---|---|---|
| 1 | Wick's first three lines are the last three | `W_INTRO` = `F_END` |
| 2 | Note signed W., then F. | `p_note` |
| 3 | Papers fill in | `p_papers` |
| 4 | "Nobody's used Flint" early | `T_INTRO` 4 |
| 5 | Bodies simplify with age | art; reinforced by `T_TAG` 3 ("I used to have two of these") |
| 6 | Row colours, Snuff dimming | art; reinforced by `T_LITTALK` 2 (Wick holds his breath at the Row) |
| 7 | Sevens everywhere | coat hooks look, `T_LATE` 1, `W_MID` 3, cask look lines |
| 8 | "every one of us" / "Them" | `W_LIT` 2-3 |
| 9 | Clock at 5:40 | clock look at `seq>=9`: "Twenty to six." |
| 10 | Chair 7 has no dust | chair 7 look |
| 11 | Approving knocks | sound; `W_IDLE` 3-4 and `T_IDLE` 5 make the "pipes" a running joke so the knock reads as someone |
| new | Wick refuses the name, then says it | `W_FLINT` 2, then `W_SEATED` 2 |
| new | Tallow wants it to work because she is next | `T_LATE` 3-4, then `T_SEATED` 3 |
| new | Wick's warnings are late by design | `W_LITTALK` 3-4: he could not have warned before, because warning is telling |

---

## 8. Audio hand-off: what to record

Only these files are new. Everything else in section 2 is already recorded or recordable from design.md.

| File(s) | Speaker | Text |
|---|---|---|
| `W_LATE_1..4` | Wick | section 2.1 |
| `W_LITTALK_1..4` | Wick | section 2.1 |
| `W_FLINT_1..3` | Wick | section 2.1 |
| `W_MID_1..4` | Wick | section 2.1 |
| `W_PAPERS9_1..2` | Wick | section 2.1 |
| `W_TITLE_1` | Wick | "There was one before you called Flint. Thorough." |
| `T_HATCH_1..3` | Tallow | section 2.2 |
| `T_LITTALK_1..2` | Tallow | section 2.2 |
| `T_FLINT_1..3` | Tallow | section 2.2 |
| `T_LATE_1..4` | Tallow | section 2.2 |
| `T_MID_1..3` | Tallow | section 2.2 |
| `T_IDLE_5` | Tallow | "Wick says it's the pipes. Bless him." |
| `T_PAPERS9_1` | Tallow | "Keeper. Oh, that's lovely. Somebody frame that." |
| `T_CHAR_1..2` | Tallow | section 2.2 |
| `S_WAIT_4..5` | Snuff | "...marsh." / "...was. marsh." |
| `F_END_1..3` | Flint | same text as `W_INTRO`, Flint's voice |

Show nodes in the current code have no id (they are built with an empty id). For file naming, use the ids in
the show tables above (`W_PAPERS`, `W_CAN`, `T_NAMED` and so on).
