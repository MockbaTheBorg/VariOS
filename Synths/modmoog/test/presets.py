#!/usr/bin/env python3
"""Render every factory patch on the PC (build/render) to build/wav/, check level, DC and bad samples."""
import array, math, os, subprocess, sys, wave

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../modcz/test"))
import importlib.util
spec = importlib.util.spec_from_file_location("mx", os.path.join(sys.path[0], "presets.py"))
src = open(spec.origin).read()
src = src.replace('NAMES = ["init", "reso-bass", "sine-bell", "pulse-brass", "square-lead", "osc3-lfo", "noise-sweep", "spread-pad"]',
                  'NAMES = ["init", "fat-bass", "solo-lead", "analog-brass", "pwm-strings", "growl-bass", "noise-wind", "poly-keys"]')
exec(compile(src, spec.origin, "exec"))
