#!/bin/bash
# test_editor_lock.sh [script] : editor_lock.sh against a lock folder of its own (never the real lock)
S=${1:-$(dirname "$0")/editor_lock.sh}; T=$(mktemp -d /d/HimalayanTruckSim_UE/claude_temp/locktest.XXXX); trap 'rm -rf "$T"' EXIT; L=$T/editor.lock; fail=0
sed "s#^L=.*#L=$L#; s/sleep 10/sleep 0.2/" "$S" > $T/lock.sh; grep -q "^L=$L\$" $T/lock.sh || { echo "the lock path was not replaced: stopped"; exit 1; }
ok(){ if [ "$1" = "$2" ]; then echo "ok   $3"; else echo "FAIL $3: got '$1', want '$2'"; fail=1; fi; }
lock(){ bash $T/lock.sh "$@" 2>>$T/err; }
owner(){ sed 's/ since.*//' $L/owner 2>/dev/null; }

# released between "is there an owner file" and stat: this stat releases the lock first, as the holder would
mkdir $T/bin; printf '#!/bin/bash\nrm -rf "%s"\nexec /usr/bin/stat "$@"\n' $L > $T/bin/stat; chmod +x $T/bin/stat
mkdir $L; echo "other since 1" > $L/owner; : > $T/err
out=$(PATH=$T/bin:$PATH lock acquire me 5); rc=$?
ok "$rc $out" "0 editor lock acquired by me" "released at the wrong moment: acquired"
ok "$(owner)" me "released at the wrong moment: the lock is really held"
ok "$(cat $T/err | grep -c 'syntax error\|No such file or directory.*owner\|operand')" 0 "released at the wrong moment: no error"
lock release me > /dev/null

mkdir $L; echo "other since 1" > $L/owner
out=$(lock acquire me 1); ok "$? $out" "1 TIMEOUT: the editor lock is held by other since 1" "a held lock is not taken"; ok "$(owner)" other "a held lock keeps its owner"
touch -d '50 minutes ago' $L/owner; lock acquire me 1 > /dev/null; ok "$? $(owner)" "1 other" "50 minutes old: not taken"
touch -d '70 minutes ago' $L/owner; lock acquire me 1 > /dev/null; ok "$? $(owner)" "0 me" "70 minutes old: taken over"
lock release me > /dev/null; ok "$(lock status)" free "released"
mkdir $L; lock acquire me 1 > /dev/null; ok $? 1 "a lock without an owner yet is not taken"; rm -rf $L

# five at once, each takes and releases the lock four times; two inside at the same moment would find the other's file
cat > $T/worker.sh <<W
for i in 1 2 3 4; do bash $T/lock.sh acquire w\$1 90 > /dev/null 2>>$T/err2 || { echo "w\$1 gave up" >> $T/clash; exit; }
mkdir $T/inside 2>/dev/null || echo "w\$1 not alone" >> $T/clash; echo x >> $T/turns; rmdir $T/inside; bash $T/lock.sh release w\$1 > /dev/null; done
W
for n in 1 2 3 4 5; do bash $T/worker.sh $n & done; wait
ok "$(wc -l < $T/turns) turns $(cat $T/clash 2>/dev/null | tr '\n' ';')" "20 turns " "five at once: every turn done, never two inside"
ok "$(grep -c 'syntax error\|operand' $T/err2 2>/dev/null)" 0 "five at once: no error"
[ $fail = 0 ] && echo "PASS" || { echo "FAILED"; sort $T/err $T/err2 2>/dev/null | cut -c1-200 | uniq -c | head -5; }; exit $fail
