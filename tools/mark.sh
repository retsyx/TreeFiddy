#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Append a timestamped operator marker to ~/m240/marks.txt (run on the Pi). Usage: mark.sh <NAME>_START|<NAME>_END
# analyze.py then reports which pins toggled inside each window of a gpiolog.py capture.
echo "$(date +%s.%N) $*" >> ~/m240/marks.txt
