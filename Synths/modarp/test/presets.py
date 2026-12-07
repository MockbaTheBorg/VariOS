#!/usr/bin/env python3
"""Render every factory patch on the PC (build/render) to build/wav/, check level, DC and bad samples
(the MOD-CZ script with this synth's patch names)."""
import os, sys

path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../modcz/test/presets.py")
src = open(path).read()
a = src.index("NAMES = [")
b = src.index("]", a) + 1
src = src.replace(src[a:b], 'NAMES = ["init", "sync-lead", "duo-brass", "ring-bell", "sh-bubbles", "pwm-bass", "rev1-squelch", '
                       '"repeat-pluck", '
                       '"odyssey-bass", "brass-stab", "pink-wind", "pwm-strings", "hollow-lead", "metal-ring", "lfo-wobble", '
                       '"touch-keys"]')
exec(compile(src, path, "exec"))
