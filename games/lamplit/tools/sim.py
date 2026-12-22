#!/usr/bin/env python3
"""LAMPLIT balance simulator.

Deterministic greedy player over assets/data/balance.json, using exactly the formulas in DESIGN.md.
Every quantity (glow, costs, production, embers) is held as log10 so values far above 1e308 work
with plain floats. Standard library only.

    python3 games/lamplit/tools/sim.py [--hours 8] [--balance path] [--quiet]
"""
import argparse
import json
import math
import os
import sys

NEG = -math.inf  # log10(0)


# ---------------------------------------------------------------- log10 arithmetic
def lg(v):
    """log10 of a balance value (number or string like "1e450" / "2.5e400")."""
    if isinstance(v, str):
        s = v.strip().lower()
        if "e" in s:
            m, e = s.split("e", 1)
            m = float(m)
            return NEG if m == 0 else math.log10(m) + float(e)
        v = float(s)
    return NEG if v == 0 else math.log10(v)


def ladd(a, b):
    if a == NEG:
        return b
    if b == NEG:
        return a
    hi, lo = (a, b) if a >= b else (b, a)
    d = lo - hi
    return hi if d < -17 else hi + math.log10(1 + 10 ** d)


def lsub(a, b):
    """log10(10^a - 10^b), a >= b (clamped to 0)."""
    if b == NEG:
        return a
    d = b - a
    if d >= 0:
        return NEG
    return a if d < -17 else a + math.log10(1 - 10 ** d)


def fmt(l):
    if l == NEG:
        return "0"
    if l < 6:
        return f"{10 ** l:,.0f}"
    e = math.floor(l)
    return f"{10 ** (l - e):.2f}e{e}"


def fmt_t(s):
    s = int(s)
    h, m = divmod(s, 3600)
    m, sec = divmod(m, 60)
    return f"{h}h{m:02d}m{sec:02d}s" if h else f"{m}m{sec:02d}s"


# ---------------------------------------------------------------- the game model
class Game:
    def __init__(self, bal):
        self.b = bal
        self.gens = bal["generators"]
        self.ids = [g["id"] for g in self.gens]
        self.idx = {g["id"]: i for i, g in enumerate(self.gens)}
        self.lr = [math.log10(g["cost_ratio"]) for g in self.gens]
        self.lcost = [lg(g["base_cost"]) for g in self.gens]
        self.lgps = [lg(g["base_gps"]) for g in self.gens]
        ms = bal["milestones"]
        self.ms = [(m["owned"], math.log10(m["mult"])) for m in ms["thresholds"]]
        self.ms_last = ms["repeat_from"]
        self.ms_every = [g.get("milestone_every", ms["repeat_every_default"]) for g in self.gens]
        self.ms_rep_base = ms["repeat_mult"]
        self.ups = bal["upgrades"]
        self.eups = bal["ember_upgrades"]
        p = bal["prestige"]
        self.p_min = lg(p["min_run_glow"])
        self.p_thr = lg(p["threshold"])
        self.p_k = lg(p["k"])
        self.p_exp = p["exponent"]
        self.p_bonus = p["bonus_per_ember"]
        # persistent (survives Dawn)
        self.embers = NEG          # unspent embers (log10)
        self.embers_total = NEG
        self.eowned = set()
        self.dawns = 0
        self.ebought = {}
        self.now = 0
        self.lifetime = NEG
        self.new_run()

    # ---- ember-upgrade derived values
    def eff_sum(self, typ, src="ember"):
        tot = 0.0
        lst = self.eups if src == "ember" else self.ups
        own = self.eowned if src == "ember" else self.uowned
        for u in lst:
            if u["id"] in own:
                for e in u["effects"]:
                    if e["type"] == typ:
                        tot += e["value"]
        return tot

    def eff_prod_log(self, typ, target=None, src="glow"):
        tot = 0.0
        lst = self.eups if src == "ember" else self.ups
        own = self.eowned if src == "ember" else self.uowned
        for u in lst:
            if u["id"] in own:
                for e in u["effects"]:
                    if e["type"] == typ and (target is None or e.get("target") == target):
                        tot += lg(e["value"])
        return tot

    def new_run(self):
        self.owned = [0] * len(self.gens)
        self.uowned = set()
        for u in self.eups:
            if u["id"] in getattr(self, "eowned", ()):
                for e in u["effects"]:
                    if e["type"] == "keep_owned":
                        i = self.idx[e["target"]]
                        self.owned[i] = max(self.owned[i], self.kept.get(i, 0))
                    if e["type"] == "keep_upgrades":
                        self.uowned |= set(x for x in e["ids"] if x in self.kept_ups)
        self.run_glow = NEG
        sg = self.eff_sum_log_max("start_glow")
        self.glow = sg
        self.recalc()

    def eff_sum_log_max(self, typ):  # largest value of an effect among owned ember upgrades
        best = NEG
        for u in self.eups:
            if u["id"] in self.eowned:
                for e in u["effects"]:
                    if e["type"] == typ:
                        best = max(best, lg(e["value"]))
        return best

    # ---- milestones
    def ms_log(self, n, i):
        every = self.ms_every[i]
        t = 0.0
        for o, m in self.ms:
            if n >= o:
                t += m
        if n >= self.ms_last + every:
            t += ((n - self.ms_last) // every) * self.rep_log
        return t

    def next_ms(self, n, i):
        every = self.ms_every[i]
        for o, _ in self.ms:
            if n < o:
                return o
        return self.ms_last + ((n - self.ms_last) // every + 1) * every

    # ---- recompute cached multipliers after any purchase
    def recalc(self):
        self.rep_log = math.log10(self.ms_rep_base + self.eff_sum("milestone_repeat_add", "ember"))
        self.all_log = self.eff_prod_log("all_mult") + self.eff_prod_log("all_mult", None, "ember")
        self.tier_log = [self.eff_prod_log("generator_mult", g) for g in self.ids]
        bonus = self.p_bonus + self.eff_sum("ember_bonus_add", "ember")
        self.ember_log = ladd(0.0, math.log10(bonus) + self.embers) if self.embers != NEG else 0.0
        self.cost_log = self.eff_prod_log("cost_mult")
        self.strike_mult_log = self.eff_prod_log("strike_mult") + self.eff_prod_log("strike_mult", None, "ember")
        self.strike_pct = self.b["strike"]["gps_pct"] + self.eff_sum("strike_gps_pct", "glow")
        self.p_exp_eff = self.p_exp + self.eff_sum("ember_exponent_add", "ember")
        self.prod = [self.tier_prod(i, self.owned[i]) for i in range(len(self.gens))]
        g = NEG
        for p in self.prod:
            g = ladd(g, p)
        self.gps = g

    def tier_prod(self, i, n):
        if n <= 0:
            return NEG
        return self.lgps[i] + math.log10(n) + self.ms_log(n, i) + self.tier_log[i] + self.all_log + self.ember_log

    def strike_log(self):
        s = self.b["strike"]
        base = math.log10(s["base"] + s["per_lamp_owned"] * sum(self.owned)) + self.strike_mult_log
        if s.get("apply_ember_bonus", True):
            base += self.ember_log
        if self.strike_pct > 0 and self.gps != NEG:
            base = ladd(base, math.log10(self.strike_pct) + self.gps)
        return base

    # ---- costs
    def cost_n(self, i, n):
        k, lr = self.owned[i], self.lr[i]
        x = n * lr
        geo = x + math.log10(1 - 10 ** (-x)) - math.log10(10 ** lr - 1)
        return self.lcost[i] + self.cost_log + k * lr + geo

    def max_aff(self, i, budget):
        if budget == NEG:
            return 0
        lr = self.lr[i]
        x = budget + math.log10(10 ** lr - 1) - (self.lcost[i] + self.cost_log + self.owned[i] * lr)
        lx1 = ladd(x, 0.0)  # log10(10^x + 1)
        n = int(math.floor(lx1 / lr + 1e-9))
        while n > 0 and self.cost_n(i, n) > budget + 1e-12:
            n -= 1
        return max(n, 0)

    # ---- unlocks
    def unlocked(self, cond):
        t = cond["type"]
        if t == "always":
            return True
        if t == "owned":
            return self.owned[self.idx[cond["target"]]] >= cond["value"]
        if t == "total_owned":
            return sum(self.owned) >= cond["value"]
        if t == "run_glow":
            return self.run_glow >= lg(cond["value"])
        if t == "dawns":
            return self.dawns >= cond["value"]
        if t == "embers_total":
            return self.embers_total >= lg(cond["value"])
        raise ValueError(t)

    # ---- prestige
    def pending_embers(self):
        if self.run_glow < self.p_min:
            return NEG
        l = self.p_k + self.eff_prod_log("ember_gain_mult", None, "ember") + self.p_exp_eff * (self.run_glow - self.p_thr)
        if l < 0:
            return NEG
        return math.log10(math.floor(10 ** l)) if l < 15 else l

    def mult_with(self, embers_log):
        bonus = self.p_bonus + self.eff_sum("ember_bonus_add", "ember")
        return ladd(0.0, math.log10(bonus) + embers_log) if embers_log != NEG else 0.0

    def dawn(self, pend):
        self.kept = {}
        self.kept_ups = set(self.uowned)
        for u in self.eups:
            if u["id"] in self.eowned:
                for e in u["effects"]:
                    if e["type"] == "keep_owned":
                        i = self.idx[e["target"]]
                        self.kept[i] = int(self.owned[i] * e.get("fraction", 1.0))
        self.embers = ladd(self.embers, pend)
        self.embers_total = ladd(self.embers_total, pend)
        self.dawns += 1
        self.buy_ember_upgrades()
        self.new_run()

    def buy_ember_upgrades(self):
        frac = self.b["sim"]["ember_spend_fraction"]
        bought = True
        while bought:
            bought = False
            for u in self.eups:
                if u["id"] in self.eowned or not self.unlocked(u["unlock"]):
                    continue
                c = lg(u["cost"])
                if c <= self.embers + math.log10(frac):
                    self.embers = lsub(self.embers, c)
                    self.eowned.add(u["id"])
                    self.ebought.setdefault(u["id"], self.now)
                    bought = True
        self.recalc()


# ---------------------------------------------------------------- greedy player
def run(bal, hours, trace=False):
    g = Game(bal)
    sim = bal["sim"]
    clicks = bal["strike"]["sim_clicks_per_second"]
    lclicks = math.log10(clicks) if clicks > 0 else NEG
    factor = math.log10(sim["dawn_when_mult_grows_by"])
    total = int(hours * 3600)
    out = []
    first_gen = {}
    first_up = {}
    dawn_log = []
    marks = {}
    mark_list = [6, 9, 12, 15, 25, 50, 100, 200, 308, 400, 500, 750, 1000]
    tier_peak_share = [0.0] * len(g.gens)
    run_start = 0
    max_glow = NEG
    for t in range(total):
        if trace and t % 600 == 0:
            print(f"[{fmt_t(t)}] glow {fmt(g.glow)} gps {fmt(g.gps)} owned {g.owned} embers {fmt(g.embers)}",
                  file=sys.stderr, flush=True)
        inc = ladd(g.gps, lclicks + g.strike_log())
        g.glow = ladd(g.glow, inc)
        g.run_glow = ladd(g.run_glow, inc)
        g.lifetime = ladd(g.lifetime, inc)
        max_glow = max(max_glow, g.glow, g.run_glow)
        if g.glow > 1e5:
            print(f"runaway: glow 1e{g.glow:.0f} at {fmt_t(t)}", file=sys.stderr)
            break
        for m in mark_list:
            if m not in marks and g.run_glow >= m:
                marks[m] = t
        # upgrades: buy any affordable unlocked one, cheapest first
        changed = True
        while changed:
            changed = False
            for u in sorted(g.ups, key=lambda u: lg(u["cost"])):
                if u["id"] in g.uowned or not g.unlocked(u["unlock"]):
                    continue
                c = lg(u["cost"])
                if c <= g.glow:
                    g.glow = lsub(g.glow, c)
                    g.uowned.add(u["id"])
                    first_up.setdefault(u["id"], t)
                    g.recalc()
                    changed = True
        # generators: best payback (cost/delta + wait), then buy; flush players use Buy Max
        for _ in range(400):
            best = None
            for i in range(len(g.gens)):
                if not g.unlocked(g.gens[i]["unlock"]):
                    continue
                k = g.owned[i]
                for n in {1, g.next_ms(k, i) - k}:
                    c = g.cost_n(i, n)
                    d = lsub(g.tier_prod(i, k + n), g.prod[i])
                    if d == NEG:
                        continue
                    pay = c - d
                    wait = NEG if c <= g.glow else (lsub(c, g.glow) - g.gps if g.gps != NEG else 99)
                    score = ladd(pay, wait)
                    if best is None or score < best[0]:
                        best = (score, i, n, c)
            if best is None or best[3] > g.glow:
                break
            _, i, n, c = best
            if c < g.glow - 3:  # cost under 0.1% of the bank: press Buy Max with a tenth of it
                n = max(n, g.max_aff(i, g.glow - 1))
                c = g.cost_n(i, n)
            g.glow = lsub(g.glow, c)
            if g.owned[i] == 0 and g.ids[i] not in first_gen:
                first_gen[g.ids[i]] = t
            g.owned[i] += n
            g.prod[i] = g.tier_prod(i, g.owned[i])
            gp = NEG
            for p in g.prod:
                gp = ladd(gp, p)
            g.gps = gp
        if t % 30 == 0 and g.gps != NEG:
            for i, p in enumerate(g.prod):
                if p != NEG:
                    tier_peak_share[i] = max(tier_peak_share[i], 10 ** (p - g.gps))
        # Dawn
        if t - run_start >= sim["min_run_seconds"] and t % 5 == 0:
            pend = g.pending_embers()
            if pend != NEG:
                cur = g.mult_with(g.embers)
                new = g.mult_with(ladd(g.embers, pend))
                if new - cur >= factor:
                    shares = [10 ** (p - g.gps) if p != NEG else 0 for p in g.prod]
                    dawn_log.append(dict(t=t, run=t - run_start, run_glow=g.run_glow, gain=pend,
                                         embers=ladd(g.embers, pend), owned=list(g.owned), shares=shares,
                                         mult=new))
                    g.now = t
                    g.dawn(pend)
                    run_start = t
    return dict(g=g, first_gen=first_gen, first_up=first_up, dawns=dawn_log, marks=marks,
                peak=tier_peak_share, max_glow=max_glow, total=total)


def offline_example(g, seconds):
    """Offline gain exactly as the game computes it (DESIGN.md, Offline)."""
    o = g.b["offline"]
    if seconds < o["min_seconds"]:
        return NEG, 0, 0
    cap = o["cap_seconds"] + g.eff_sum("offline_cap_add", "glow") + g.eff_sum("offline_cap_add", "ember")
    eff = min(o["max_efficiency"], o["efficiency"] + g.eff_sum("offline_efficiency_add", "ember"))
    s = min(seconds, cap)
    return g.gps + math.log10(s * eff), s, eff


def report(bal, r, hours):
    g = r["g"]
    print(f"LAMPLIT sim: {hours:g} h active play, {bal['strike']['sim_clicks_per_second']} strikes/s, "
          f"Dawn when ember multiplier grows x{bal['sim']['dawn_when_mult_grows_by']}")
    print("\nFirst of each generator:")
    for gen in g.gens:
        t = r["first_gen"].get(gen["id"])
        print(f"  {gen['name']:<13} {fmt_t(t) if t is not None else 'never'}")
    print("\nFirst run glow marks (log10 run glow -> time):")
    print("  " + "  ".join(f"1e{m}@{fmt_t(t)}" for m, t in sorted(r["marks"].items())))
    print("\nDawns:")
    print(f"  {'#':>3} {'at':>10} {'run':>9} {'run glow':>10} {'+embers':>10} {'embers':>10} {'mult':>10}  top tier shares")
    nd = len(r["dawns"])
    for n, d in enumerate(r["dawns"], 1):
        if not (n <= 10 or n % 10 == 0 or n == nd):
            continue
        top = sorted(range(len(d["shares"])), key=lambda i: -d["shares"][i])[:3]
        ts = ", ".join(f"{g.ids[i]} {d['shares'][i]*100:.0f}%" for i in top)
        print(f"  {n:>3} {fmt_t(d['t']):>10} {fmt_t(d['run']):>9} {fmt(d['run_glow']):>10} {fmt(d['gain']):>10} "
              f"{fmt(d['embers']):>10} {fmt(d['mult']):>10}  {ts}")
    print("  (first 10, every 10th and the last shown)")
    print(f"\nDawns in {hours:g} h: {len(r['dawns'])}")
    print(f"Largest glow reached: 1e{r['max_glow']:.1f}   lifetime glow: 1e{g.lifetime:.1f}   "
          f"embers (unspent): {fmt(g.embers)}")
    print(f"End of sim: owned {dict(zip(g.ids, g.owned))}")
    print(f"Glow upgrades bought this run: {len(g.uowned)}/{len(g.ups)}; ember upgrades: "
          f"{len(g.eowned)}/{len(g.eups)} {sorted(g.eowned)}")
    print("\nPeak share of production per tier (no tier useless):")
    print("  " + ", ".join(f"{g.ids[i]} {p*100:.0f}%" for i, p in enumerate(r["peak"])))
    print("\nEmber upgrades bought at:")
    print("  " + ", ".join(f"{k}@{fmt_t(v)}" for k, v in sorted(g.ebought.items(), key=lambda kv: kv[1])))
    print("\nFirst purchase of each glow upgrade:")
    print("  " + ", ".join(f"{k}@{fmt_t(v)}" for k, v in sorted(r["first_up"].items(), key=lambda kv: kv[1])))
    never = [u["id"] for u in g.ups if u["id"] not in r["first_up"]]
    if never:
        print(f"  never bought: {never}")
    og, s, eff = offline_example(g, 12 * 3600)
    print(f"\nOffline example: 12 h away at the end state (gps {fmt(g.gps)}) -> counted {fmt_t(s)} "
          f"at {eff * 100:.0f}% = {fmt(og)} glow")


def check(r):
    """Pacing targets (DESIGN.md, Balance targets). Returns a process exit code."""
    fails = []
    d1 = r["dawns"][0]["t"] if r["dawns"] else None
    if d1 is None or not 25 * 60 <= d1 <= 40 * 60:
        fails.append(f"first Dawn at {d1} s, want 25-40 min")
    t308 = r["marks"].get(308)
    if t308 is None or not 3 * 3600 <= t308 <= 5 * 3600:
        fails.append(f"1e308 reached at {t308} s, want 3-5 h")
    lantern = r["first_gen"].get("lantern_row")
    if lantern is None or lantern > 15 * 60:
        fails.append(f"first Lantern Row at {lantern} s, want < 15 min")
    for gid, share in zip(r["g"].ids, r["peak"]):
        if share < 0.15:
            fails.append(f"{gid} never above {share:.0%} of production")
    for f in fails:
        print("CHECK FAILED:", f)
    print("\nCHECK", "FAILED" if fails else "passed")
    return 1 if fails else 0


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--balance", default=os.path.join(here, "..", "assets", "data", "balance.json"))
    ap.add_argument("--hours", type=float, default=8.0)
    ap.add_argument("--check", action="store_true", help="exit 1 if the pacing targets in DESIGN.md are missed")
    ap.add_argument("--trace", action="store_true", help="progress every 10 simulated minutes on stderr")
    args = ap.parse_args()
    with open(args.balance) as f:
        bal = json.load(f)
    r = run(bal, args.hours, args.trace)
    report(bal, r, args.hours)
    if args.check:
        sys.exit(check(r))


if __name__ == "__main__":
    main()
