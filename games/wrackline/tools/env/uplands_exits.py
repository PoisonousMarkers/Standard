"""Static Uplands extraction sites. The moving hardware belongs to RaidProps."""
import uplands_breach
import uplands_hoist


def layout(s):
    uplands_breach.layout(s)
    uplands_hoist.layout(s)


def draw(s, m):
    uplands_breach.draw(s, m)
    uplands_hoist.draw(s, m)
