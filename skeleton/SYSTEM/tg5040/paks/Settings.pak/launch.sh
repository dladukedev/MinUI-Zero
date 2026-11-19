#!/bin/sh
# MinUI Zero Settings: the device-wide toggles on one screen, drawn like the in-game Options
# (label, value, a description under the list; Dan, 2026-09-16: "similar to Frontend design").
# Every row is also a small file on the card (README > Flags): this pak only creates or removes
# those files, so the computer path keeps working and nothing on an existing card migrates.
# ONE script, duplicated per platform (parity rule: change one, diff the others); the
# device-specific lines are guarded. settings.elf draws and reports, this script applies.

CARD="$SDCARD_PATH"
SHARED="$SHARED_USERDATA_PATH"
NO_RECENTS="$CARD/no-recents"
NO_LISTS="$CARD/no-lists"
LOCK_LISTS="$CARD/lock-lists"
FOCUS="$CARD/focus"
FOCUS_LIST="$CARD/focus-list.txt"
MEDIA_ICONS="$CARD/media-icons.txt"
NO_HINTS="$CARD/no-hints"
DEEP_SLEEP_OFF="$SHARED/disable-deep-sleep"
WTXT="$CARD/wifi.txt"
WOFF="$CARD/wifi.txt.off"

# a flag counts with or without .txt, exactly as the launcher reads it (flagExists): a Windows-made
# no-recents.txt showed On here and could never be cleared from the device (audit 2026-09-24)
has_flag() { [ -f "$1" ] || [ -f "$1.txt" ]; }
clear_flag() { rm -f "$1" "$1.txt"; }
flag_off() { if has_flag "$1"; then echo Off; else echo On; fi; } # file present = Off (the opt-out flags)

# WiFi: the card's wifi.txt stays the ONE source of truth (SSID:password, opt-in by existing). The
# row shows the real state and flips the file between wifi.txt and wifi.txt.off. No file, no row
# (Dan, 2026-09-16: "I don't think we should promote networking, it's mostly for dev tooling").
wifi_state() { # prints: up <ip> | joined | down
	S=$(cat /sys/class/net/wlan0/operstate 2>/dev/null)
	if [ "$S" = "up" ]; then
		IP=$(ip -4 addr show wlan0 2>/dev/null | sed -n 's/.*inet \([0-9.]*\).*/\1/p' | head -1)
		[ -n "$IP" ] || IP=$(ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p') # busybox without ip (h700)
		[ -n "$IP" ] && echo "up $IP" || echo "joined"
	else
		echo "down"
	fi
}
wifi_ssid() { sed '/^#/d;/^[[:space:]]*$/d' "$1" | head -1 | cut -d: -f1; }
# Anbernic boards without a radio (bin/board radio; empty on the platforms that have no bin/board): none = no row,
# missing = the driver loaded and no chip answered (the RG35XX 2024), said in the row so Off stays reachable
RADIO=$(sh "$SYSTEM_PATH/bin/board" radio 2>/dev/null)
wifi_row() { # sets WIFI_VALUES WIFI_CURRENT WIFI_DESC
	if [ -f "$WTXT" ]; then
		WIFI_VALUES="On|Off"; WIFI_CURRENT=On
		[ "$(sh "$SYSTEM_PATH/bin/board" radio 2>/dev/null)" = missing ] && { WIFI_DESC="No WiFi chip found on this handheld."; return; }
		case "$(wifi_state)" in
			up*)    WIFI_DESC="Connected to \"$(wifi_ssid "$WTXT")\", IP $(wifi_state | cut -d' ' -f2)." ;;
			joined) WIFI_DESC="Joining \"$(wifi_ssid "$WTXT")\"..." ;;
			*)      WIFI_DESC="Not connected to \"$(wifi_ssid "$WTXT")\" yet.\nTakes a minute, or the password is wrong." ;;
		esac
	else
		WIFI_VALUES="On|Off"; WIFI_CURRENT=Off
		WIFI_DESC="On: connects to \"$(wifi_ssid "$WOFF")\"."   # SSH only follows on TrimUI (audit 2026-09-24): not promised here
		# Off keeps the driver loaded, so a chip found missing stays missing (Codex review 2026-11-04)
		[ "$(sh "$SYSTEM_PATH/bin/board" radio 2>/dev/null)" = missing ] && WIFI_DESC="No WiFi chip found on this handheld."
	fi
}
wifi_off() {
	mv "$WTXT" "$WOFF"; sync
	# take the radio down NOW, not just at next boot
	# by pid: the Brick's busybox killall does nothing to applets, so udhcpc kept running (audit 2026-09-23)
	for p in $(pidof wpa_supplicant udhcpc 2>/dev/null); do kill "$p" 2>/dev/null; done
	ifconfig wlan0 down 2>/dev/null
	command -v rfkill >/dev/null 2>&1 && rfkill block wifi 2>/dev/null
	# Miyoo: the PMIC can cut the radio's power rail entirely (guarded no-op elsewhere)
	[ -x /customer/app/axp_test ] && /customer/app/axp_test wifioff >/dev/null 2>&1
}
wifi_on() {
	mv "$WOFF" "$WTXT"; sync
	# bring the radio up NOW: the same step the boot path runs, per platform
	sh "$SYSTEM_PATH/bin/wifi-up.sh" >/dev/null 2>&1 &
}

while :; do
	set --
	set -- "$@" recents   "Recents"   "On|Off" "$(flag_off "$NO_RECENTS")"   "On: Recently Played on the main menu.\nOff: hidden, and plays are not recorded."
	set -- "$@" lists "Lists" "On|Off" "$(flag_off "$NO_LISTS")" "Show Favorites and named lists on the main menu."
	if has_flag "$LOCK_LISTS"; then LIST_LOCK=Locked; else LIST_LOCK=Unlocked; fi
	set -- "$@" lists_lock "Lists Lock" "Unlocked|Locked" "$LIST_LOCK" "Locked: disable the Y shortcut for editing lists."
	if has_flag "$FOCUS"; then FOCUS_ON=On; else FOCUS_ON=Off; fi
	LIST_VALUES=$(settings.elf --list-names | awk '{ printf "%s%s", NR == 1 ? "" : "|", $0 }')
	LIST_CURRENT=$(settings.elf --focus-list)
	set -- "$@" focus "Focus" "Off|On" "$FOCUS_ON" "On: show your chosen list on the main menu.\nSELECT + START opens Settings."
	set -- "$@" focus_list "Focus List" "${LIST_VALUES:-Favorites}" "${LIST_CURRENT:-Favorites}" "Choose the list to show in Focus Mode."
	ICON_MODE=$(sed -n '1{s/\r.*//;p;q;}' "$MEDIA_ICONS" 2>/dev/null)
	case "$ICON_MODE" in All|None) ;; *) ICON_MODE=Lists ;; esac
	set -- "$@" media_icons "Media Icons" "All|Lists|None" "$ICON_MODE" "All: include game folders.\nLists: Favorites, named lists, Focus and Recents."
	set -- "$@" hints "Menu Hints" "On|Off" "$(flag_off "$NO_HINTS")" "On: button hints under each list.\nOff: hidden, and lists show one more row."
	# deep sleep exists on TrimUI and Anbernic; the Miyoo cannot (its bin/suspend is the faux sleep). On h700 only
	# the boards that carry the sleep flag (bin/board; PLAT_supportsDeepSleep reads the same table) suspend.
	if [ "$PLATFORM" != "miyoomini" ] && { [ "$PLATFORM" != "h700" ] || sh "$SDCARD_PATH/.system/h700/bin/board" has sleep; }; then
		set -- "$@" deepsleep "Deep Sleep" "On|Off" "$(if [ -f "$DEEP_SLEEP_OFF" ]; then echo Off; else echo On; fi)" "On: suspends to RAM when idle. Near-zero\npower, wakes instantly. Off: sleeps like stock."
	fi
	# Optimize CPU (TrimUI only; Dan, 2026-09-16: "saying it's been optimized or not"). The pak
	# keeps its own reviewed state machine; this row only READS this chip's result and hands off
	# to the pak on A. Same slot layout as the pak: undervolt/chips/<serial>/.
	UV_PAK="$SYSTEM_PATH/paks/Optimize CPU.pak/launch.sh"
	if [ -f "$UV_PAK" ]; then
		UV_DIR="$USERDATA_PATH/undervolt"
		UV_CHIP=$(grep sunxi_serial /sys/class/sunxi_info/sys_info 2>/dev/null | awk -F: '{print $2}' | tr -d ' \t\r\n')
		UV_SLOT="$UV_DIR/chips/$UV_CHIP"
		if [ -f "$UV_DIR/ARMED" ]; then
			UV_N=$(grep -cE '^[0-9]+ (CLIFF|DONE)' "$UV_SLOT/margins.log" 2>/dev/null)
			# uvmap.sh holds this lock while it measures; armed without it = paused until a restart
			if [ -d /tmp/uvmap.lock ]; then
				UV_VALUE="Measuring"
				UV_DESC="${UV_N:-0} of 8 steps done. Keep it charging.\nPress A for details."
			else
				UV_VALUE="Paused"
				UV_DESC="${UV_N:-0} of 8 steps done. Plug in, then restart.\nPress A for details."
			fi
		elif [ -n "$UV_CHIP" ] && [ -f "$UV_SLOT/table.conf" ] && [ -f "$UV_SLOT/calibration" ] && [ "$(tr -d ' \t\r\n' < "$UV_SLOT/table.chip" 2>/dev/null)" = "$UV_CHIP" ]; then
			UV_VALUE="Optimized"
			UV_DESC="Undervolted to this chip's measured minimum.\nPress A to manage."
		elif [ -n "$UV_CHIP" ] && [ -f "$UV_SLOT/table.conf.reverted" ] && [ -f "$UV_SLOT/calibration" ]; then
			UV_VALUE="Stock"
			UV_DESC="Saved tuning available, factory voltage now.\nPress A to re-enable."
		else
			UV_VALUE="Stock"
			UV_DESC="Finds this chip's lowest safe voltage.\nCooler, longer battery, same speed. Press A."
		fi
		set -- "$@" optimize "Optimize CPU" "" "$UV_VALUE" "$UV_DESC"
	fi
	# TrimUI: a dev card on WiFi without wifi.txt gets one first, or it had no row (bin/wifi-adopt.sh; absent elsewhere,
	# where WiFi comes from wifi.txt alone)
	[ -f "$SYSTEM_PATH/bin/wifi-adopt.sh" ] && sh "$SYSTEM_PATH/bin/wifi-adopt.sh" 2>/dev/null
	if { [ -f "$WTXT" ] || [ -f "$WOFF" ]; } && [ "$RADIO" != none ]; then
		wifi_row
		set -- "$@" wifi "WiFi" "$WIFI_VALUES" "$WIFI_CURRENT" "$WIFI_DESC"
	fi
	# same 12/24 h choice as the clock tool and the menu clock (clock.elf keeps it in show_24hour)
	if [ -f "$USERDATA_PATH/show_24hour" ]; then NOW=$(date '+%H:%M'); else NOW=$(date '+%l:%M %p' | sed 's/^ *//'); fi
	set -- "$@" datetime "Date & Time" "" "$NOW" "Press A to set. The clock can also\nshow on the main menu."

	OUT=$(settings.elf --title "Settings" --brightness "$@")
	AGAIN=0
	while IFS= read -r line; do
		case "$line" in
			recents=On)    clear_flag "$NO_RECENTS" ;;
			recents=Off)   touch "$NO_RECENTS" ;;
			lists=On)      clear_flag "$NO_LISTS" ;;
			lists=Off)     touch "$NO_LISTS" ;;
			lists_lock=Unlocked) clear_flag "$LOCK_LISTS" ;;
			lists_lock=Locked)   touch "$LOCK_LISTS" ;;
			focus=Off) clear_flag "$FOCUS" ;;
			focus=On)  touch "$FOCUS" ;;
			focus_list=*)
				printf '%s\n' "${line#focus_list=}" > "$FOCUS_LIST.tmp" &&
					mv "$FOCUS_LIST.tmp" "$FOCUS_LIST" ;;
			media_icons=All|media_icons=Lists|media_icons=None)
				printf '%s\n' "${line#media_icons=}" > "$MEDIA_ICONS.tmp" &&
					mv "$MEDIA_ICONS.tmp" "$MEDIA_ICONS" ;;
			hints=On)      clear_flag "$NO_HINTS" ;;
			hints=Off)     touch "$NO_HINTS" ;;
			deepsleep=On)  rm -f "$DEEP_SLEEP_OFF" ;;
			deepsleep=Off) touch "$DEEP_SLEEP_OFF" ;;
			wifi=On)       [ -f "$WOFF" ] && wifi_on ;; # B leaves Settings: reopening it to show the new state needed a second B (Dan, 2026-11-19)
			wifi=Off)      [ -f "$WTXT" ] && wifi_off ;;
			OPEN=datetime) clock.elf; AGAIN=1 ;;
			OPEN=optimize) sh "$UV_PAK"; AGAIN=1 ;;
		esac
	done <<EOF
$OUT
EOF
	sync
	[ "$AGAIN" = "1" ] || break
done
