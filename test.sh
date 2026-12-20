#!/bin/bash

SCRIPT_DIR=$(cd $(dirname $0); pwd)
TEST_DIR=$SCRIPT_DIR/test
TEST=${1:-all}

echo -e "\ncleanup data:"

rm -rf $TEST_DIR
mkdir -p $TEST_DIR/files_in
mkdir -p $TEST_DIR/files_out

echo -e "\nprepare data:"

cat - > $TEST_DIR/files_in/file_0<<EOT
AAA

AAA 222
CCC 222
TEST AAA
EOT

cat - > $TEST_DIR/files_in/file_1<<EOT
sdvmiksfqs
TEST 11111111
SLFKSLDkfj
111111 TEST SDFMLSDF
dfsldkfjsldf
EOT

cat - > $TEST_DIR/files_in/file_2<<EOT
2222222
TEST 22222222
SLFKSLDkfj
222222 TEST SDFMLSDF
dfsldkfjsldf
EOT

cat - > $TEST_DIR/files_in/file_pass<<EOT
# user
app1_user: test # no white chars allowed
app2_user: test # no white chars allowed

# password
app1_pwd: "_super_P@ssW0rd_" # strong password > 16
app2_pwd: "_super_P@ssW0rd_" # strong password > 16
EOT

cat - > $TEST_DIR/files_out/append<<EOT
EXISTING LINE 1
EXISTING LINE 2
EOT

cat - > $TEST_DIR/files_out/write<<EOT
EXISTING LINE 1
EXISTING LINE 2
EOT

mkdir -p $TEST_DIR/files_to_mv
touch $TEST_DIR/files_to_mv/file1\ to\'\ mv.txt
touch $TEST_DIR/files_to_mv/file2\ to\'\ mv.txt

echo -e "\ntest = $TEST"

if [[ $TEST == 1 || $TEST == all ]]; then
    echo -e "\ntest 1:"
    cat $TEST_DIR/files_in/file_0 | $SCRIPT_DIR/led -v AA || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 2 || $TEST == all ]]; then
    echo -e "\ntest 2:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 3 || $TEST == all ]]; then
    echo -e "\ntest 3:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -F -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 4 || $TEST == all ]]; then
    echo -e "\ntest 4:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -W$TEST_DIR/files_out/write -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 5 || $TEST == all ]]; then
    echo -e "\ntest 5:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -A$TEST_DIR/files_out/append -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 6 || $TEST == all ]]; then
    echo -e "\ntest 6:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -D$TEST_DIR/files_out -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 7 || $TEST == all ]]; then
    echo -e "\ntest 7:"
    ls $TEST_DIR/files_in/file_0 | $SCRIPT_DIR/led -v AA -W$TEST_DIR/files_out/file_0 -f | $SCRIPT_DIR/led -v 'TE.*' -W$TEST_DIR/files_out/file_02 -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 9 || $TEST == all ]]; then
    echo -e "\ntest 9:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v AA -E.out1 -f | $SCRIPT_DIR/led -v 'TE.*' -E.out2 -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 10 || $TEST == all ]]; then
    echo -e "\ntest 10:"
    ls $TEST_DIR/files_in/file_pass | $SCRIPT_DIR/led -v _pwd -E.enc 'b64e/_pwd: "(.+)"/' -f | $SCRIPT_DIR/led -v _pwd -E.dec 'b64d/_pwd: "(.+)"/' -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 11 || $TEST == all ]]; then
    echo -e "\ntest 11:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led _pwd -F 'b64e/(.+)' -f | $SCRIPT_DIR/led -r _pwd -E.dec 'b64d/(.+)' -f || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 12 || $TEST == all ]]; then
    echo -e "\ntest 12:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v r// fnu// 's//$R $0/' || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 13 || $TEST == all ]]; then
    echo -e "\ntest 13:"
    ls $TEST_DIR/files_to_mv/* | $SCRIPT_DIR/led -v she// r// shu// fnc// 's//mv $R $0/' -X || [ $? -eq 1 ] || exit 1
fi

if [[ $TEST == 14 || $TEST == all ]]; then
    echo -e "\ntest 14:"
    cat - > $TEST_DIR/files_in/multiline.txt<<EOT
FLAG
EXISTING LINE 1
EXISTING LINE 2
FLAG
EXISTING LINE 3
EXISTING LINE 4
EOT
    $SCRIPT_DIR/led -v -p 's/[^a]EXISTING.*LINE..$/replaced/s'  -W$TEST_DIR/files_out/multiline.txt -f $TEST_DIR/files_in/multiline.txt || [ $? -eq 1 ] || exit 1
cat $TEST_DIR/files_out/multiline.txt
fi

if [[ $TEST == 15 || $TEST == all ]]; then
    echo -e "\ntest 15:"
    BIG_LINE_LEN=600000
    {
        printf 'BIGLINE:'
        head -c $BIG_LINE_LEN /dev/zero | tr '\0' 'x'
        printf ':TAIL\n'
    } > $TEST_DIR/files_in/bigline.txt
    $SCRIPT_DIR/led -v 's/^BIGLINE:(x+):TAIL$/BIGLINE:$1:OK/' -W$TEST_DIR/files_out/bigline.txt -f $TEST_DIR/files_in/bigline.txt || [ $? -eq 1 ] || exit 1
    test $(wc -c < $TEST_DIR/files_out/bigline.txt) -eq $((8 + BIG_LINE_LEN + 3 + 1)) || exit 1
    test "$(tail -c 4 $TEST_DIR/files_out/bigline.txt)" = ":OK" || exit 1
    echo "big line: $(wc -c < $TEST_DIR/files_out/bigline.txt) bytes OK"
fi

if [[ $TEST == 16 || $TEST == all ]]; then
    echo -e "\ntest 16:"
    {
        printf 'PACK-BEGIN\n'
        for i in {1..400}; do printf 'PACK-LINE-%03d-xxxxxxxxxxxxxxxxxxxxxxxx\n' "$i"; done
        printf 'PACK-END\n'
    } > $TEST_DIR/files_in/pack_big.txt
    $SCRIPT_DIR/led -v -p 's/(?s)^PACK-BEGIN\n.*PACK-END$/PACKED-OK/' -W$TEST_DIR/files_out/pack_big.txt -f $TEST_DIR/files_in/pack_big.txt || [ $? -eq 1 ] || exit 1
    test "$(cat $TEST_DIR/files_out/pack_big.txt)" = "PACKED-OK" || exit 1
    echo "big packed file: $(wc -c < $TEST_DIR/files_in/pack_big.txt) bytes in, $(wc -c < $TEST_DIR/files_out/pack_big.txt) bytes out OK"
fi

if [[ $TEST == 17 || $TEST == all ]]; then
    echo -e "\ntest 17:"
    printf 'A\nB\n' | $SCRIPT_DIR/led -v -p 's//X/s' > $TEST_DIR/files_out/subst_default.txt || [ $? -eq 1 ] || exit 1
    test "$(cat $TEST_DIR/files_out/subst_default.txt)" = "X" || exit 1
    printf 'A\nB\n' | $SCRIPT_DIR/led -v -p 's/^[AB]$/X/gm' > $TEST_DIR/files_out/subst_multiline.txt || [ $? -eq 1 ] || exit 1
    test "$(cat $TEST_DIR/files_out/subst_multiline.txt)" = $'X\nX' || exit 1
    echo "substitute compile flags OK"
fi

if [[ $TEST == 18 || $TEST == all ]]; then
    echo -e "\ntest 18:"
    printf 'A\nB\n' | $SCRIPT_DIR/led -x 'B' > $TEST_DIR/files_out/exit_ok.txt || exit 1
    test "$(cat $TEST_DIR/files_out/exit_ok.txt)" = "B" || exit 1
    printf '' | $SCRIPT_DIR/led -x > $TEST_DIR/files_out/exit_empty.txt
    test $? -eq 1 || exit 1
    printf 'A\nB\n' | $SCRIPT_DIR/led -x -s '^Z$' > $TEST_DIR/files_out/exit_nomatch.txt
    test $? -eq 1 || exit 1
    printf 'A\n' | $SCRIPT_DIR/led -x -Z >/dev/null 2>&1
    test $? -eq 2 || exit 1
    echo "exit code mode OK"
fi

if [[ $TEST == 19 || $TEST == all ]]; then
    echo -e "\ntest 19:"
    printf 'A\nB\n' | $SCRIPT_DIR/led 'B' >/dev/null || exit 1
    printf 'A\nB\n' | $SCRIPT_DIR/led 'Z' >/dev/null
    test $? -eq 1 || exit 1
    printf 'A\n' | $SCRIPT_DIR/led 's/A/C/' >/dev/null || exit 1
    printf 'A\n' | $SCRIPT_DIR/led 's/Z/C/' >/dev/null
    test $? -eq 1 || exit 1
    printf 'a\n' | $SCRIPT_DIR/led 'cu/' >/dev/null || exit 1
    printf 'A\n' | $SCRIPT_DIR/led 'cu/' >/dev/null
    test $? -eq 1 || exit 1
    $SCRIPT_DIR/led -Z >/dev/null 2>&1
    test $? -eq 2 || exit 1
    printf 'A\n' | $SCRIPT_DIR/led '(' >/dev/null 2>&1
    test $? -eq 3 || exit 1
    $SCRIPT_DIR/led -f /tmp/opencode/led-no-such-file >/dev/null 2>&1
    test $? -eq 4 || exit 1
    echo "standard exit code mode OK"
fi

if [[ $TEST == 20 || $TEST == all ]]; then
    echo -e "\ntest 20:"
    cat - > $TEST_DIR/files_in/selector.txt<<EOT
BEGIN
a
STOP
b
c
END
EOT
    $SCRIPT_DIR/led 'BEGIN' 'STOP' -f $TEST_DIR/files_in/selector.txt > $TEST_DIR/files_out/sel_stop.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_stop.txt)" = $'BEGIN\na' || exit 1
    $SCRIPT_DIR/led 'BEGIN' 'STOP' +1 -f $TEST_DIR/files_in/selector.txt > $TEST_DIR/files_out/sel_stop1.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_stop1.txt)" = $'BEGIN\na\nSTOP' || exit 1
    $SCRIPT_DIR/led 'BEGIN' 'STOP' +2 -f $TEST_DIR/files_in/selector.txt > $TEST_DIR/files_out/sel_stop2.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_stop2.txt)" = $'BEGIN\na\nSTOP\nb' || exit 1
    $SCRIPT_DIR/led 'BEGIN' +1 'STOP' +1 -f $TEST_DIR/files_in/selector.txt > $TEST_DIR/files_out/sel_both.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_both.txt)" = $'a\nSTOP' || exit 1
    echo "selector stop shift OK"
fi

if [[ $TEST == 21 || $TEST == all ]]; then
    echo -e "\ntest 21:"
    cat - > $TEST_DIR/files_in/selector_lines.txt<<EOT
l1
l2
l3
l4
l5
l6
EOT
    $SCRIPT_DIR/led 2 -f $TEST_DIR/files_in/selector_lines.txt > $TEST_DIR/files_out/sel_line.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_line.txt)" = "l2" || exit 1
    $SCRIPT_DIR/led 2 4 -f $TEST_DIR/files_in/selector_lines.txt > $TEST_DIR/files_out/sel_line_stop.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_line_stop.txt)" = $'l2\nl3' || exit 1
    $SCRIPT_DIR/led 2 '>3' -f $TEST_DIR/files_in/selector_lines.txt > $TEST_DIR/files_out/sel_count_stop.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_count_stop.txt)" = $'l2\nl3\nl4' || exit 1
    $SCRIPT_DIR/led 'l2' 5 -f $TEST_DIR/files_in/selector_lines.txt > $TEST_DIR/files_out/sel_regex_line_stop.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_regex_line_stop.txt)" = $'l2\nl3\nl4' || exit 1
    $SCRIPT_DIR/led 'l2' '>3' -f $TEST_DIR/files_in/selector_lines.txt > $TEST_DIR/files_out/sel_regex_count_stop.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_regex_count_stop.txt)" = $'l2\nl3\nl4' || exit 1
    printf 'a\nb\n' | $SCRIPT_DIR/led 'a' +1 -p > $TEST_DIR/files_out/sel_pack_eof.txt || exit 1
    test "$(cat $TEST_DIR/files_out/sel_pack_eof.txt)" = "b" || exit 1
    echo "selector line/count OK"
fi

if [[ $TEST == 22 || $TEST == all ]]; then
    echo -e "\ntest 22:"
    printf 'user=alice\n' | $SCRIPT_DIR/led 'kv//user/=' > $TEST_DIR/files_out/kv_single.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_single.txt)" = "alice" || exit 1
    printf '  user = alice\n' | $SCRIPT_DIR/led 'kv//user/=' > $TEST_DIR/files_out/kv_blanks_eq.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_blanks_eq.txt)" = "alice" || exit 1
    printf '  user :\talice\n' | $SCRIPT_DIR/led 'kv//user/:' > $TEST_DIR/files_out/kv_blanks_colon.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_blanks_colon.txt)" = "alice" || exit 1
    printf 'key value\n' | $SCRIPT_DIR/led 'kv//key' > $TEST_DIR/files_out/kv_blank_default.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_blank_default.txt)" = "value" || exit 1
    printf 'key     value\n' | $SCRIPT_DIR/led 'kv//key' > $TEST_DIR/files_out/kv_blank_multi.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_blank_multi.txt)" = "value" || exit 1
    printf 'user\talice\n' | $SCRIPT_DIR/led 'kv//user' > $TEST_DIR/files_out/kv_blank_tab.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_blank_tab.txt)" = "alice" || exit 1
    cat - > $TEST_DIR/files_in/kv_record.txt<<EOT
protocol=https
host=github.com
username=alice
password=s3=cret
EOT
    $SCRIPT_DIR/led -p 'kv//username,password/=' -f $TEST_DIR/files_in/kv_record.txt > $TEST_DIR/files_out/kv_record.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_record.txt)" = $'alice\ns3=cret' || exit 1
    cat - > $TEST_DIR/files_in/kv_ssh_config.txt<<EOT
Host example.com
    HostName example.com
    User    alice
    Port    2222
EOT
    $SCRIPT_DIR/led -p 'kv//HostName,User,Port' -f $TEST_DIR/files_in/kv_ssh_config.txt > $TEST_DIR/files_out/kv_ssh_config.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_ssh_config.txt)" = $'example.com\nalice\n2222' || exit 1
    printf 'user: alice\nrole: admin\n' | $SCRIPT_DIR/led -p 'kv//user,role/:' > $TEST_DIR/files_out/kv_sep.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_sep.txt)" = $'alice\nadmin' || exit 1
    printf 'a=1\nb=2\n' | $SCRIPT_DIR/led -p 'kv//b,a,c/=' > $TEST_DIR/files_out/kv_order.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_order.txt)" = $'2\n1' || exit 1
    printf 'xx a=1 yy\n' | $SCRIPT_DIR/led 'kv/(a=\w+)/a/=' > $TEST_DIR/files_out/kv_zone.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_zone.txt)" = "xx 1 yy" || exit 1
    printf 'username=x\n' | $SCRIPT_DIR/led 'kv//user/=' > $TEST_DIR/files_out/kv_boundary.txt || exit 1
    test "$(cat $TEST_DIR/files_out/kv_boundary.txt)" = "" || exit 1
    echo "key value OK"
fi

echo -e "\nfiles:"
ls -1 $TEST_DIR/files_in/*
ls -1 $TEST_DIR/files_out/*
ls -1 $TEST_DIR/files_to_mv/*

echo -e "\ntest SUCCESS"
