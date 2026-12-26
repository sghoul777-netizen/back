#!/system/bin/sh
MOD=${0%/*}
until [ "$(getprop sys.boot_completed)" = 1 ]; do sleep 5; done
sleep 30
rm -f "$MOD/boot_count"
