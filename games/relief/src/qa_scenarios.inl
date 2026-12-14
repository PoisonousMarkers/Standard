// QA scenarios for RELIEF. Included inside ReliefScene, so they drive the same rules,
// collision and hover ray that a player uses. Run with --qa <name>:
//
//   walk        walk the whole milestone by moving through doorways and aiming at things
//   ooo         at every step, try every interactable with every held item first
//   double      repeat the hook knocks and the seven bells inside their delay windows
//   clockfirst  wind the clock first, let it reach six, ring out, then play the sequence
//   pale        fill the lantern with pale oil, try the Lamp, then recover at the black cask
//   doorstuck   close the Lamp Room door on yourself and try to walk out
//
// Each run logs "qa FAIL: ..." for every problem and ends with "qa <name> PASSED/FAILED",
// plus frame time stats ("qa frames: ...").

using QaAction = std::function<bool(float)>; // returns true when finished

void buildQa(const std::string& name) {
    m_qaName = name;
    auto& q = m_qa;
    auto wait = [](float s) {
        auto t = std::make_shared<float>(0.0f);
        return QaAction([t, s](float dt) { return (*t += dt) >= s; });
    };
    auto once = [](std::function<void()> fn) { return QaAction([fn](float) { fn(); return true; }); };

    q.push_back(wait(3.0f));
    if (name == "walk") buildQaWalk(wait, once);
    else if (name == "ooo") buildQaOutOfOrder(wait, once);
    else if (name == "double") buildQaDouble(wait, once);
    else if (name == "clockfirst") buildQaClockFirst(wait, once);
    else if (name == "pale") buildQaPale(wait, once);
    else if (name == "doorstuck") buildQaDoorStuck(wait, once);
    else qaFail("unknown scenario " + name);
    q.push_back(once([this] { qaFinish(); }));
}

void qaFail(const std::string& why) {
    std::string inv;
    for (auto& sl : m_state.slots) inv += (sl.empty() ? std::string("-") : sl) + " ";
    SD_ERROR("qa FAIL: {} (seq {}, area {}, pos {:.2f} {:.2f}, holding {})", why, m_state.seq(), m_area, m_pos.x, m_pos.z, inv);
    m_qaFailed = true;
}

void qaFinish() {
    std::vector<float> f = m_qaFrames;
    if (!f.empty()) {
        std::sort(f.begin(), f.end());
        double sum = 0;
        for (float v : f) sum += v;
        float avg = static_cast<float>(sum / f.size());
        auto pct = [&](float p) { return f[std::min(f.size() - 1, static_cast<size_t>(p * f.size()))]; };
        size_t over = 0;
        for (float v : f)
            if (v > 1.0f / 55.0f) ++over;
        SD_INFO("qa frames: n={} avg={:.2f}ms ({:.1f} fps) p50={:.2f}ms p95={:.2f}ms p99={:.2f}ms max={:.2f}ms over18ms={}",
                f.size(), avg * 1000, 1.0f / avg, pct(0.5f) * 1000, pct(0.95f) * 1000, pct(0.99f) * 1000, f.back() * 1000, over);
    }
    SD_INFO("qa {} {}", m_qaName, m_qaFailed ? "FAILED" : "PASSED");
    app().quit();
}

void runQa(float dtRaw, float dt) {
    if (m_time > 3.0f) m_qaFrames.push_back(dtRaw);
    while (!m_qa.empty()) {
        if (!m_qa.front()(dt)) break;
        m_qa.pop_front();
        dt = 0.0f;
    }
    m_qaTotal += dt;
    if (m_qaTotal > 900.0f) {
        qaFail("scenario timed out");
        m_qa.clear();
        qaFinish();
    }
}

// --- building blocks --------------------------------------------------------------

void qaSelect(const std::string& item) {
    m_state.selected = -1;
    for (int i = 0; i < 4; ++i)
        if (!item.empty() && m_state.slots[i] == item) m_state.selected = i;
    if (!item.empty() && m_state.selected < 0) qaFail("cannot select " + item + ": not held");
}

// Direct use, as the self test does (skips reach and aim).
void qaUse(const std::string& id, const std::string& item) {
    qaSelect(item);
    if (Interactable* it = findInteractable(id)) interact(*it);
    else qaFail("no interactable " + id);
    skipUi();
}

// Aim the camera at the interactable from where you stand, then use whatever the hover ray finds.
void qaAimUse(const std::string& id, const std::string& item) {
    Interactable* it = findInteractable(id);
    if (!it) return qaFail("no interactable " + id);
    vec3 target = (it->box.min + it->box.max) * 0.5f;
    vec3 eye = m_pos + vec3(0, kEyeHeight, 0);
    vec3 d = target - eye;
    m_yaw = std::atan2(-d.x, -d.z);
    m_pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    updateCamera();
    updateHover();
    if (!m_hover) return qaFail("aimed at " + id + " but nothing is in reach (dist " + std::to_string(glm::length(d)) + ")");
    if (m_hover->id != id) return qaFail("aimed at " + id + " but the ray hits " + m_hover->id);
    qaSelect(item);
    interact(*m_hover);
    skipUi();
}

// Walk through waypoints with the real movement speed and collision.
QaAction qaWalk(std::vector<vec3> path) {
    auto idx = std::make_shared<size_t>(0);
    auto stuck = std::make_shared<float>(0.0f);
    return [this, path, idx, stuck](float dt) {
        if (*idx >= path.size()) return true;
        vec3 goal = path[*idx];
        vec3 d = goal - m_pos;
        d.y = 0;
        float dist = glm::length(d);
        if (dist < 0.12f) {
            ++*idx;
            *stuck = 0.0f;
            return *idx >= path.size();
        }
        m_yaw = std::atan2(-d.x, -d.z);
        vec3 before = m_pos;
        m_pos += d / dist * std::min(dist, kWalkSpeed * std::max(dt, 1.0f / 60.0f));
        collide(m_pos);
        updateCamera();
        if (glm::length(m_pos - before) < 0.002f) *stuck += std::max(dt, 1.0f / 60.0f);
        else *stuck = 0.0f;
        if (*stuck > 1.5f) {
            qaFail("blocked walking to " + std::to_string(goal.x) + "," + std::to_string(goal.z));
            m_pos = goal; // teleport on so the rest of the run can continue
            ++*idx;
            *stuck = 0.0f;
        }
        return false;
    };
}

void qaExpectSeq(int v) {
    if (m_state.seq() != v) qaFail("seq is " + std::to_string(m_state.seq()) + ", expected " + std::to_string(v));
    else SD_INFO("qa ok: seq = {}", v);
}
void qaExpectItem(const std::string& item, bool want = true) {
    if (m_state.has(item) != want) qaFail(std::string(want ? "missing item " : "unexpected item ") + item);
}
void qaCheckInventory() {
    // No duplicates, never two lanterns, papers always held.
    std::vector<std::string> seen;
    int lanterns = 0;
    for (auto& s : m_state.slots) {
        if (s.empty()) continue;
        if (std::find(seen.begin(), seen.end(), s) != seen.end()) qaFail("duplicate item " + s);
        seen.push_back(s);
        if (isLantern(s)) ++lanterns;
    }
    if (lanterns > 1) qaFail("holding " + std::to_string(lanterns) + " lanterns");
    if (!m_state.has("papers")) qaFail("papers lost");
}

template <class W, class O>
void qaPlayCorrect(W wait, O once, int fromSeq) {
    // Teleport-and-use version of the correct sequence from any seq up to 6.
    auto& q = m_qa;
    if (fromSeq <= 0) {
        q.push_back(once([this] { m_pos = {-8.5f, 0, 2.2f}; qaUse("hatch", ""); }));
        q.push_back(wait(0.5f));
        q.push_back(once([this] { qaUse("hatch", ""); }));
        q.push_back(wait(0.5f));
        q.push_back(once([this] { qaUse("hatch", ""); }));
        q.push_back(wait(4.5f));
        q.push_back(once([this] { qaExpectSeq(1); }));
    }
    if (fromSeq <= 1) {
        q.push_back(once([this] { m_pos = {7.6f, 0, 2.4f}; qaUse("bed7_blanket", ""); }));
        q.push_back(wait(1.2f));
        q.push_back(once([this] { qaUse("bed7_blanket", ""); }));
        q.push_back(wait(0.5f));
        q.push_back(once([this] { qaExpectSeq(2); }));
    }
    if (fromSeq <= 2) {
        q.push_back(once([this] { if (!m_state.has("charcoal")) qaUse("tallow", "lantern_unlit"); qaExpectItem("charcoal"); }));
        q.push_back(once([this] { qaUse("ledger", "charcoal"); }));
        q.push_back(wait(2.0f));
        q.push_back(once([this] { qaExpectSeq(3); }));
    }
    if (fromSeq <= 3) {
        q.push_back(once([this] {
            if (m_state.has("lantern_pale")) qaUse("cask_black", "lantern_pale");
            else qaUse("cask_black", "lantern_named");
        }));
        q.push_back(wait(2.5f));
        q.push_back(once([this] { qaExpectSeq(4); }));
    }
    if (fromSeq <= 4) {
        q.push_back(once([this] {
            if (!m_state.get("lamp_fed")) {
                for (int i = 0; i < 4 && !m_state.has("can_empty") && !m_state.has("can_full"); ++i) {
                    qaUse("wick", "");
                    if (m_state.has("can_empty")) SD_INFO("qa: Wick gave the can on talk {}", i + 1);
                }
                if (m_state.has("can_empty")) qaUse("drum_pale", "can_empty");
                qaUse("lamp", "can_full");
            }
        }));
        q.push_back(wait(0.3f));
        q.push_back(once([this] { qaUse("lamp", "lantern_dark"); }));
        q.push_back(wait(1.5f));
        q.push_back(once([this] { qaExpectSeq(5); qaExpectItem("lantern_lit"); }));
    }
    if (fromSeq <= 5) {
        for (int i = 0; i < 7; ++i) {
            q.push_back(once([this] { qaUse("bell_rope", ""); }));
            q.push_back(wait(0.4f));
        }
        q.push_back(wait(3.5f));
        q.push_back(once([this] { qaExpectSeq(6); }));
    }
}

// --- scenarios ----------------------------------------------------------------------

template <class W, class O>
void buildQaWalk(W wait, O once) {
    auto& q = m_qa;
    auto shot = [this](const std::string& n) { app().renderer().requestCapture("qa_walk_" + n + ".png"); };
    const vec3 hallToKitchen[] = {{-2.5f, 0, -3.5f}, {-5.0f, 0, -3.5f}};
    const vec3 kitchenToPantry[] = {{-5.0f, 0, -0.5f}, {-8.5f, 0, -0.5f}, {-8.4f, 0, 1.6f}};
    // Talk to Wick first (he gives the can).
    q.push_back(qaWalk({{0.6f, 0, 0.0f}}));
    q.push_back(once([this] { qaAimUse("wick", ""); qaExpectItem("can_empty"); }));
    // Step 1: walk to the pantry and knock three times on the hatch.
    q.push_back(qaWalk({hallToKitchen[0], hallToKitchen[1], kitchenToPantry[0], kitchenToPantry[1], kitchenToPantry[2], {-8.5f, 0, 2.3f}}));
    for (int i = 0; i < 3; ++i) {
        q.push_back(once([this] { qaAimUse("hatch", ""); }));
        q.push_back(wait(0.5f));
    }
    q.push_back(wait(4.0f));
    q.push_back(once([this] { qaExpectSeq(1); }));
    // Step 2: the dormitory.
    q.push_back(qaWalk({kitchenToPantry[1], kitchenToPantry[0], hallToKitchen[1], hallToKitchen[0], {0.0f, 0, -1.0f}, {3.0f, 0, -2.0f}, {5.0f, 0, -2.0f}, {7.0f, 0, 1.6f}}));
    q.push_back(once([this] { qaAimUse("bed7_blanket", ""); }));
    q.push_back(wait(1.2f));
    q.push_back(once([shot] { shot("bed7"); }));
    q.push_back(wait(0.2f));
    q.push_back(once([this] { qaAimUse("bed7_blanket", ""); }));
    q.push_back(wait(0.5f));
    q.push_back(once([this] { qaExpectSeq(2); }));
    // Step 3: Tallow, then the ledger.
    q.push_back(qaWalk({{5.0f, 0, -2.0f}, {3.0f, 0, -2.0f}, {0.0f, 0, -1.0f}, hallToKitchen[0], hallToKitchen[1], {-7.6f, 0, -3.4f}}));
    q.push_back(once([this] { qaAimUse("tallow", "lantern_unlit"); qaExpectItem("charcoal"); }));
    q.push_back(qaWalk({hallToKitchen[1], hallToKitchen[0], {0.0f, 0, -4.2f}, {2.3f, 0, -4.3f}}));
    q.push_back(once([this] { qaAimUse("ledger", "charcoal"); }));
    q.push_back(wait(2.0f));
    q.push_back(once([this] { qaExpectSeq(3); }));
    // Chores and step 4: pale drum for the can, black cask for the lantern.
    q.push_back(qaWalk({{0.0f, 0, -4.2f}, hallToKitchen[0], hallToKitchen[1], kitchenToPantry[0], kitchenToPantry[1], kitchenToPantry[2], {-8.5f, 0, 2.6f}}));
    q.push_back(once([this] { qaAimUse("drum_pale", "can_empty"); qaExpectItem("can_full"); }));
    q.push_back(qaWalk({{-8.6f, 0, 3.6f}}));
    q.push_back(once([this] { qaAimUse("cask_black", "lantern_named"); }));
    q.push_back(wait(2.5f));
    q.push_back(once([this] { qaExpectSeq(4); }));
    // Step 5: open the Lamp door, feed the Lamp, light the lantern.
    q.push_back(qaWalk({kitchenToPantry[1], kitchenToPantry[0], hallToKitchen[1], hallToKitchen[0], {0.0f, 0, -3.8f}}));
    q.push_back(once([this] { qaAimUse("lamp_door", ""); }));
    q.push_back(wait(1.2f));
    q.push_back(qaWalk({{0.0f, 0, -5.0f}, {0.0f, 0, -6.2f}}));
    q.push_back(once([this] { qaAimUse("lamp", "can_full"); }));
    q.push_back(wait(2.2f));
    q.push_back(once([this] { qaAimUse("lamp", "lantern_dark"); }));
    q.push_back(wait(1.5f));
    q.push_back(once([this] { qaExpectSeq(5); qaExpectItem("lantern_lit"); }));
    q.push_back(once([shot] { shot("lamp"); }));
    // Step 6: seven bells while holding the lit lantern.
    q.push_back(qaWalk({{0.0f, 0, -5.0f}, {0.0f, 0, -3.5f}, {-1.2f, 0, 3.6f}}));
    for (int i = 0; i < 7; ++i) {
        q.push_back(once([this] { qaAimUse("bell_rope", "lantern_lit"); }));
        q.push_back(wait(0.6f));
    }
    q.push_back(wait(3.5f));
    q.push_back(once([this] { qaExpectSeq(6); }));
    q.push_back(qaWalk({{-2.6f, 0, 2.5f}}));
    q.push_back(once([this] { qaAimUse("row_slot_7", "lantern_lit"); }));
    q.push_back(wait(1.0f));
    q.push_back(once([this] { qaExpectItem("lantern_lit"); qaCheckInventory(); }));
    q.push_back(once([shot] { shot("row"); }));
    q.push_back(wait(0.3f));
}

template <class W, class O>
void buildQaOutOfOrder(W wait, O once) {
    auto& q = m_qa;
    // Every interactable, with every held item and empty hands, at every seq before its step.
    const std::vector<std::string> ids = {"front_door", "lamp_door", "note", "ledger", "clock", "bell_rope", "coat_hooks",
                                          "row_1", "row_2", "row_3", "row_4", "row_5", "row_6", "row_slot_7", "pot",
                                          "drum_pale", "cask_black", "hatch", "bed_1", "bed_4", "bed_6", "bed7_blanket",
                                          "lamp", "wick", "tallow"};
    auto isCorrect = [](int seq, const std::string& id, const std::string& item) {
        switch (seq) {
        case 0: return id == "hatch";
        case 1: return id == "bed7_blanket" && item.empty();
        case 2: return id == "ledger" && item == "charcoal";
        case 3: return id == "cask_black" && isLantern(item);
        case 4: return id == "lamp" && item == "lantern_dark";
        case 5: return id == "bell_rope";
        default: return false;
        }
    };
    for (int seq = 0; seq <= 5; ++seq) {
        q.push_back(once([this, seq] { SD_INFO("qa: out-of-order round at seq {}", seq); }));
        for (const auto& id : ids) {
            // Items are read when the action runs, so the round uses whatever is held then.
            for (int slot = -1; slot < 4; ++slot) {
                q.push_back(once([this, seq, id, slot, isCorrect] {
                    std::string item = slot < 0 ? std::string() : m_state.slots[slot];
                    if (slot >= 0 && item.empty()) return;
                    if (isCorrect(seq, id, item)) return;
                    if (m_state.seq() != seq) return;
                    qaUse(id, item);
                }));
                q.push_back(wait(0.12f));
            }
            if (id == "bell_rope") q.push_back(wait(3.2f)); // let the pull count lapse
        }
        q.push_back(wait(4.0f)); // every delayed rule has fired
        q.push_back(once([this, seq] {
            qaExpectSeq(seq);
            qaCheckInventory();
            if (seq >= 2 && m_state.lantern().empty()) qaFail("lantern lost");
        }));
        // Now play the correct step for this seq.
        qaPlayCorrectStep(wait, once, seq);
    }
}

template <class W, class O>
void qaPlayCorrectStep(W wait, O once, int seq) {
    // One step of qaPlayCorrect.
    std::deque<QaAction> saved;
    std::swap(saved, m_qa);
    qaPlayCorrect(wait, once, seq);
    // qaPlayCorrect plays from seq to the end: keep only the actions up to the first seq check.
    std::deque<QaAction> all;
    std::swap(all, m_qa);
    m_qa = std::move(saved);
    // Each step block in qaPlayCorrect ends with exactly one expect action; count them by seq.
    static const int lengths[6] = {7, 5, 4, 3, 5, 16};
    for (int i = 0; i < lengths[seq] && !all.empty(); ++i) {
        m_qa.push_back(std::move(all.front()));
        all.pop_front();
    }
}

template <class W, class O>
void buildQaDouble(W wait, O once) {
    auto& q = m_qa;
    // Six knocks: the second three land inside the 3.6 s before step 1 fires.
    q.push_back(once([this] { m_pos = {-8.5f, 0, 2.2f}; }));
    for (int i = 0; i < 6; ++i) {
        q.push_back(once([this] { qaUse("hatch", ""); }));
        q.push_back(wait(0.5f));
    }
    q.push_back(wait(5.0f));
    q.push_back(once([this] { qaExpectSeq(1); SD_INFO("qa: check the log for how many times 'seq -> 1' fired"); }));
    qaPlayCorrect(wait, once, 1);
    // Fourteen pulls: the second seven land inside the 3 s before step 6 fires.
    q.push_back(once([this] { SD_INFO("qa: fourteen bell pulls"); }));
    for (int i = 0; i < 7; ++i) {
        q.push_back(once([this] { qaUse("bell_rope", ""); }));
        q.push_back(wait(0.2f));
    }
    q.push_back(wait(4.0f));
}

template <class W, class O>
void buildQaClockFirst(W wait, O once) {
    auto& q = m_qa;
    q.push_back(once([this] { qaUse("clock", ""); }));
    q.push_back(wait(126.0f)); // 20 minutes at 6 s each
    q.push_back(once([this] {
        if (!m_state.get("six_reached")) qaFail("clock did not reach six after 126 s");
        qaUse("bell_rope", "");
        if (!m_state.get("rung_out")) qaFail("ringing at six did not ring out");
    }));
    q.push_back(wait(5.0f));
    qaPlayCorrect(wait, once, 0);
    q.push_back(once([this] { qaCheckInventory(); }));
}

template <class W, class O>
void buildQaPale(W wait, O once) {
    auto& q = m_qa;
    qaPlayCorrectStep(wait, once, 0);
    qaPlayCorrectStep(wait, once, 1);
    qaPlayCorrectStep(wait, once, 2);
    q.push_back(once([this] { qaUse("drum_pale", "lantern_named"); qaExpectItem("lantern_pale"); }));
    q.push_back(once([this] { for (int i = 0; i < 4 && !m_state.has("can_empty"); ++i) qaUse("wick", ""); qaUse("drum_pale", "can_empty"); qaUse("lamp", "can_full"); }));
    q.push_back(wait(0.5f));
    q.push_back(once([this] { qaUse("lamp", "lantern_pale"); }));
    q.push_back(wait(1.5f));
    q.push_back(once([this] {
        // Design: pale oil fails at the Lamp; the black cask accepts lantern_pale and fixes it.
        SD_INFO("qa: after the Lamp the pale lantern is now '{}'", m_state.lantern());
        qaExpectSeq(3);
    }));
    q.push_back(once([this] { qaUse("drum_pale", "lantern_named"); }));
    q.push_back(once([this] { qaUse("cask_black", m_state.lantern()); }));
    q.push_back(wait(2.5f));
    q.push_back(once([this] { qaExpectSeq(4); qaExpectItem("lantern_dark"); }));
    qaPlayCorrectStep(wait, once, 4);
    qaPlayCorrectStep(wait, once, 5);
}

template <class W, class O>
void buildQaDoorStuck(W wait, O once) {
    auto& q = m_qa;
    q.push_back(qaWalk({{0.0f, 0, -3.8f}}));
    q.push_back(once([this] { qaAimUse("lamp_door", ""); }));
    q.push_back(wait(1.2f));
    q.push_back(qaWalk({{0.0f, 0, -5.0f}}));
    // Standing in the doorway, turn round and close the door.
    q.push_back(once([this] { qaUse("lamp_door", ""); }));
    q.push_back(wait(1.2f));
    q.push_back(once([this] { app().renderer().requestCapture("qa_doorstuck.png"); }));
    q.push_back(wait(0.2f));
    q.push_back(once([this] { SD_INFO("qa: closed the door while in the doorway, pos {:.2f} {:.2f}", m_pos.x, m_pos.z); }));
    q.push_back(qaWalk({{0.0f, 0, -3.5f}}));
    q.push_back(qaWalk({{0.0f, 0, -6.0f}}));
    q.push_back(once([this] { SD_INFO("qa: ended at {:.2f} {:.2f} in {}", m_pos.x, m_pos.z, m_area); }));
}

std::deque<QaAction> m_qa;
std::vector<float> m_qaFrames;
std::string m_qaName;
float m_qaTotal = 0.0f;
bool m_qaFailed = false;
