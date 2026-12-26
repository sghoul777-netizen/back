#!/system/bin/sh
MOD=${0%/*}
LOG=$MOD/voicefocus.log
echo "boot $(date)" > "$LOG"

# boot guard: two boots in a row without reaching boot_completed disable the module
n=$(cat "$MOD/boot_count" 2>/dev/null || echo 0)
if [ "$n" -ge 2 ]; then
  touch "$MOD/disable"; rm -f "$MOD/boot_count"; echo "disabled by boot guard" >> "$LOG"; exit 0
fi
echo $((n + 1)) > "$MOD/boot_count"

# vendor soundfx dir: tmpfs copy of the stock libraries plus ours
SRC=/vendor/lib64/soundfx
TMP=/dev/voicefocus_soundfx
mkdir -p $TMP && mount -t tmpfs -o mode=0755 tmpfs $TMP || { echo "tmpfs failed" >> "$LOG"; exit 0; }
cp -a $SRC/. $TMP/
cp "$MOD/libvoicefocusaidl.so" $TMP/
chmod 0644 $TMP/*.so
for f in $TMP/*.so; do
  ref=$SRC/${f##*/}; [ -e "$ref" ] || ref=$SRC/libdownmixaidl.so
  chcon --reference="$ref" "$f"
done
chcon --reference=$SRC $TMP
mount --bind $TMP $SRC || { echo "bind soundfx failed" >> "$LOG"; exit 0; }

SKU=$(getprop ro.boot.product.vendor.sku)
i=0
for cfg in /odm/etc/audio_effects_config.xml /vendor/etc/audio/sku_$SKU/audio_effects_config.xml; do
  [ -f "$cfg" ] || continue
  i=$((i + 1)); new=$TMP/.config$i.xml
  awk -f "$MOD/patch.awk" "$cfg" > $new
  grep -q libvoicefocusaidl $new || { echo "patch failed: $cfg" >> "$LOG"; continue; }
  chmod 0644 $new; chcon --reference="$cfg" $new
  mount --bind $new "$cfg" && echo "patched $cfg" >> "$LOG"
done
