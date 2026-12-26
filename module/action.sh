#!/system/bin/sh
# "Action" button in KernelSU Next: collect diagnostics
MOD=${0%/*}
OUT=/sdcard/Download/voicefocus_log.txt
{
  cat "$MOD/voicefocus.log"
  echo "mode=$(getprop persist.vendor.audio.voicefocus)"
  ls -lZ /vendor/lib64/soundfx/libvoicefocusaidl.so
  echo "--- logcat"; logcat -d -b all | grep -iE "voicefocus|AHAL_Effect|avc.*audio" | tail -n 150
  echo "--- audio_flinger"; dumpsys media.audio_flinger | grep -i -B3 -A8 voicefocus
} > $OUT 2>&1
echo "Лог сохранён: $OUT"
