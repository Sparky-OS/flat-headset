#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Same source pins, same team, same bundle IDs; replace without uninstalling.
# --fresh-profiles: new signing profiles, so the three apps get their whole time again before the old one is over.
set -euo pipefail
exec bash "$(cd "$(dirname "$0")" && pwd)/first-session.sh" "$@"
