#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copy Flat Headset's log (flat-headset.log and flat-headset.previous.log) from the phone on its cable into a new
# folder of the session directory; installs nothing. Usage: phone-logs.sh --work DIR
set -euo pipefail
exec bash "$(cd "$(dirname "$0")" && pwd)/first-session.sh" --logs "$@"
