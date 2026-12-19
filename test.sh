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
    cat $TEST_DIR/files_in/file_0 | $SCRIPT_DIR/led -v AA || exit 1
fi

if [[ $TEST == 2 || $TEST == all ]]; then
    echo -e "\ntest 2:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -f || exit 1
fi

if [[ $TEST == 3 || $TEST == all ]]; then
    echo -e "\ntest 3:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -F -f || exit 1
fi

if [[ $TEST == 4 || $TEST == all ]]; then
    echo -e "\ntest 4:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -W$TEST_DIR/files_out/write -f || exit 1
fi

if [[ $TEST == 5 || $TEST == all ]]; then
    echo -e "\ntest 5:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -A$TEST_DIR/files_out/append -f || exit 1
fi

if [[ $TEST == 6 || $TEST == all ]]; then
    echo -e "\ntest 6:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v TEST -D$TEST_DIR/files_out -f || exit 1
fi

if [[ $TEST == 7 || $TEST == all ]]; then
    echo -e "\ntest 7:"
    ls $TEST_DIR/files_in/file_0 | $SCRIPT_DIR/led -v AA -W$TEST_DIR/files_out/file_0 -f | $SCRIPT_DIR/led -v 'TE.*' -W$TEST_DIR/files_out/file_02 -f || exit 1
fi

if [[ $TEST == 9 || $TEST == all ]]; then
    echo -e "\ntest 9:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v AA -E.out1 -f | $SCRIPT_DIR/led -v 'TE.*' -E.out2 -f || exit 1
fi

if [[ $TEST == 10 || $TEST == all ]]; then
    echo -e "\ntest 10:"
    ls $TEST_DIR/files_in/file_pass | $SCRIPT_DIR/led -v _pwd -E.enc 'b64e/_pwd: "(.+)"/' -f | $SCRIPT_DIR/led -v _pwd -E.dec 'b64d/_pwd: "(.+)"/' -f || exit 1
fi

if [[ $TEST == 11 || $TEST == all ]]; then
    echo -e "\ntest 11:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led _pwd -F 'b64e/(.+)' -f | $SCRIPT_DIR/led -r _pwd -E.dec 'b64d/(.+)' -f || exit 1
fi

if [[ $TEST == 12 || $TEST == all ]]; then
    echo -e "\ntest 12:"
    ls $TEST_DIR/files_in/* | $SCRIPT_DIR/led -v r// fnu// 's//$R $0/' || exit 1
fi

if [[ $TEST == 13 || $TEST == all ]]; then
    echo -e "\ntest 13:"
    ls $TEST_DIR/files_to_mv/* | $SCRIPT_DIR/led -v she// r// shu// fnc// 's//mv $R $0/' -X || exit 1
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
    $SCRIPT_DIR/led -v -p 's/[^a]EXISTING.*LINE..$/replaced/s'  -W$TEST_DIR/files_out/multiline.txt -f $TEST_DIR/files_in/multiline.txt || exit 1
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
    $SCRIPT_DIR/led -v 's/^BIGLINE:(x+):TAIL$/BIGLINE:$1:OK/' -W$TEST_DIR/files_out/bigline.txt -f $TEST_DIR/files_in/bigline.txt || exit 1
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
    $SCRIPT_DIR/led -v -p 's/(?s)^PACK-BEGIN\n.*PACK-END$/PACKED-OK/' -W$TEST_DIR/files_out/pack_big.txt -f $TEST_DIR/files_in/pack_big.txt || exit 1
    test "$(cat $TEST_DIR/files_out/pack_big.txt)" = "PACKED-OK" || exit 1
    echo "big packed file: $(wc -c < $TEST_DIR/files_in/pack_big.txt) bytes in, $(wc -c < $TEST_DIR/files_out/pack_big.txt) bytes out OK"
fi

if [[ $TEST == 17 || $TEST == all ]]; then
    echo -e "\ntest 17:"
    printf 'A\nB\n' | $SCRIPT_DIR/led -v -p 's//X/s' > $TEST_DIR/files_out/subst_default.txt || exit 1
    test "$(cat $TEST_DIR/files_out/subst_default.txt)" = "X" || exit 1
    printf 'A\nB\n' | $SCRIPT_DIR/led -v -p 's/^[AB]$/X/gm' > $TEST_DIR/files_out/subst_multiline.txt || exit 1
    test "$(cat $TEST_DIR/files_out/subst_multiline.txt)" = $'X\nX' || exit 1
    echo "substitute compile flags OK"
fi

echo -e "\nfiles:"
ls -1 $TEST_DIR/files_in/*
ls -1 $TEST_DIR/files_out/*
ls -1 $TEST_DIR/files_to_mv/*

echo -e "\ntest SUCCESS"
