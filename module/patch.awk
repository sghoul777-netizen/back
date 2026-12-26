# Adds the VoiceFocus effect to audio_effects_config.xml and attaches it to capture sources.
function stream(t) { print "        <stream type=\"" t "\">\n            <apply effect=\"voicefocus\"/>\n        </stream>" }
function missing(   i) { for (i = 1; i <= 4; i++) if (!(want[i] in done)) { stream(want[i]); done[want[i]] = 1 } }
BEGIN { split("mic voice_communication voice_recognition camcorder", want, " ") }
/<!--/ { comment = 1 }
comment { print; if (/-->/) comment = 0; next }
/<\/libraries>/ { print "        <library name=\"voicefocus\" path=\"libvoicefocusaidl.so\"/>" }
/<\/effects>/ { print "        <effect name=\"voicefocus\" library=\"voicefocus\" uuid=\"7f2a1c10-5b0e-4c2a-9e31-6a1d0f0c0002\" type=\"7f2a1c10-5b0e-4c2a-9e31-6a1d0f0c0001\"/>" }
/<preprocess>/ { pre = 1; seen = 1 }
pre && /<stream / { match($0, /type="[^"]*"/); cur = substr($0, RSTART + 6, RLENGTH - 7) }
pre && /<\/stream>/ {
    for (i = 1; i <= 4; i++) if (want[i] == cur) { print "            <apply effect=\"voicefocus\"/>"; done[cur] = 1 }
    cur = ""
}
/<\/preprocess>/ { missing(); pre = 0 }
/<\/audio_effects_conf>/ { if (!seen) { print "    <preprocess>"; missing(); print "    </preprocess>" } }
{ print }
