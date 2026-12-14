/**
 * @file js_selftest.cc
 * @brief Run the JavaScript checks for browser --selftest.
 *
 * Exercise the interpreter before the browser creates a window.
 */

int js_selftest_binding_is_true(char *name) {
    int name_len = b_strlen(name);
    int name_off = js_str_intern(name, name_len);
    if (name_off < 0)
        return 0;
    int binding = js_lookup_binding(jsc_cur, name_off, name_len);
    return binding >= 0 && jb_tag[binding] == JS_VAL_BOOL && js_number_truth(jb_num[binding]);
}

void js_number_selftest() {
    char *script = "var cupidClose=1.0000005;"
                   "var cupidTiny=.0000001;"
                   "var cupidLarge=5e3;"
                   "var cupidNan=0/0;"
                   "var cupidInfinity=1/0;"
                   "var cupidNegativeInfinity=-1/0;"
                   "var cupidNegativeZero=-0;"
                   "var cupidRemainder=1%0;"
                   "var cupidLiteral=cupidClose>1&&cupidTiny&&cupidLarge===5000;"
                   "var cupidSignedExp=5e+3===5000&&5e-3>0.004&&5e-3<0.006;"
                   "var cupidUpperExp=2E2===200&&2E-2>0.019&&2E-2<0.021;"
                   "var cupidOrder=1<2&&2<=2&&3>=2;"
                   "var cupidDivide=cupidNan!==cupidNan&&!cupidNan&&"
                   "cupidInfinity>cupidLarge;"
                   "var cupidDivideAssign=1;cupidDivideAssign/=0;"
                   "var cupidDivideAssignOk=cupidDivideAssign===cupidInfinity;"
                   "var cupidNegativeZeroOk=1/cupidNegativeZero==="
                   "cupidNegativeInfinity;"
                   "var cupidRemainderOk=cupidRemainder!==cupidRemainder;"
                   "var cupidCap=1e999999999999999999999999999999999999999;"
                   "var cupidCapOk=cupidCap===cupidInfinity;"
                   "var cupidRadix=0xff===255&&0X10===16&&"
                   "0b1010===10&&0B11===3&&0o17===15&&0O10===8;"
                   "var cupidSeparators=1_000===1000&&0xff_ff===65535&&"
                   "0b1010_0101===165&&0o7_7===63&&1_2.5===12.5&&"
                   "1e1_0===1e10;"
                   "var cupidStringInvalid=+'12x';"
                   "var cupidStringSeparator=+'1_0';"
                   "var cupidSignedRadix=+'+0x10';"
                   "var cupidBadRadixString=+'0b2';"
                   "var cupidUndefinedNumber=+undefined;"
                   "var cupidStringNegativeZero=+'  -0  ';"
                   "var cupidToNumber=+''===0&&+'  12.5e1  '===125&&"
                   "+'\\t42\\n'===42&&"
                   "+'0x10'===16&&+'0b11'===3&&+'0o10'===8&&"
                   "+'Infinity'===cupidInfinity&&"
                   "+'-Infinity'===cupidNegativeInfinity&&"
                   "cupidStringInvalid!==cupidStringInvalid&&"
                   "cupidStringSeparator!==cupidStringSeparator&&"
                   "cupidSignedRadix!==cupidSignedRadix&&"
                   "cupidBadRadixString!==cupidBadRadixString&&"
                   "cupidUndefinedNumber!==cupidUndefinedNumber&&"
                   "1/cupidStringNegativeZero===cupidNegativeInfinity;"
                   "var cupidLooseEq=0==false&&'0'==false&&'1'==true&&false==''&&"
                   "null==undefined&&!(0==undefined)&&!(0==null)&&"
                   "!(''==undefined)&&!(0==='0')&&!(cupidNan==cupidNan);"
                   "var cupidStringOrder='10'<'2'&&'2'>'10'&&"
                   "'same'<='same'&&'same'>='same'&&!('10'<2);"
                   "var cupidLargeRemainder=1e20%3;"
                   "var cupidNegativeRemainder=-5%2;"
                   "var cupidFiniteInfinityRemainder=5%cupidInfinity;"
                   "var cupidInfiniteRemainder=cupidInfinity%2;"
                   "var cupidLargeFmod=cupidLargeRemainder===1&&"
                   "cupidNegativeRemainder===-1&&"
                   "cupidFiniteInfinityRemainder===5&&"
                   "cupidInfiniteRemainder!==cupidInfiniteRemainder&&"
                   "1/(-4%2)===cupidNegativeInfinity;"
                   "var cupidModAssign=1e20;cupidModAssign%=3;"
                   "var cupidModZero=-4;cupidModZero%=2;"
                   "var cupidModMemberCalls=0;var cupidModMemberOriginal={value:10};"
                   "var cupidModMemberOther={value:9};"
                   "var cupidModMemberCurrent=cupidModMemberOriginal;"
                   "function cupidModMemberTarget(){cupidModMemberCalls+=1;"
                   "return cupidModMemberCurrent;}"
                   "function cupidModMemberRhs(){cupidModMemberCurrent=cupidModMemberOther;"
                   "return 4;}cupidModMemberTarget().value%=cupidModMemberRhs();"
                   "var cupidModIndexCalls=0;var cupidModIndexPosition=0;"
                   "var cupidModIndex=[10,9];"
                   "function cupidModIndexKey(){cupidModIndexCalls+=1;"
                   "return cupidModIndexPosition++;}"
                   "cupidModIndex[cupidModIndexKey()]%=4;"
                   "var cupidAssignmentCount=0;while(cupidAssignmentCount<1100){"
                   "cupidAssignmentCount=cupidAssignmentCount+1;}"
                   "function cupidBindingRhs(cupidBindingParam){"
                   "var cupidBindingLocal=7;return cupidBindingParam;}"
                   "cupidOuterAfterCall=cupidBindingRhs(3);"
                   "var cupidShadow=1;function cupidMakeShadow(){"
                   "var cupidShadow=2;return function(){return cupidShadow;};}"
                   "var cupidShadowClosure=cupidMakeShadow();cupidShadow=3;"
                   "var cupidModAssignOk=cupidModAssign===1&&"
                   "1/cupidModZero===cupidNegativeInfinity&&"
                   "cupidModMemberCalls===1&&cupidModMemberOriginal.value===2&&"
                   "cupidModMemberOther.value===9&&"
                   "cupidModMemberCurrent===cupidModMemberOther&&"
                   "cupidModIndexCalls===1&&cupidModIndexPosition===1&&"
                   "cupidModIndex[0]===2&&cupidModIndex[1]===9&&"
                   "cupidAssignmentCount===1100&&cupidOuterAfterCall===3&&"
                   "cupidBindingLocal===undefined&&cupidBindingParam===undefined&&"
                   "cupidShadowClosure()===2&&cupidShadow===3;"
                   "var cupidConcat='Cupid';cupidConcat+=42;"
                   "var cupidRightConcat=7;cupidRightConcat+=' cats';"
                   "var cupidNullConcat='Cupid';cupidNullConcat+=null;"
                   "var cupidPlusMemberCalls=0;"
                   "var cupidPlusMemberOriginal={value:'A'};"
                   "var cupidPlusMemberOther={value:'Z'};"
                   "var cupidPlusMemberCurrent=cupidPlusMemberOriginal;"
                   "function cupidPlusMemberTarget(){cupidPlusMemberCalls+=1;"
                   "return cupidPlusMemberCurrent;}"
                   "function cupidPlusMemberRhs(){"
                   "cupidPlusMemberCurrent=cupidPlusMemberOther;return 'B';}"
                   "cupidPlusMemberTarget().value+=cupidPlusMemberRhs();"
                   "var cupidPlusIndexCalls=0;var cupidPlusIndexPosition=0;"
                   "var cupidPlusIndex=['A','Z'];"
                   "function cupidPlusIndexKey(){cupidPlusIndexCalls+=1;"
                   "return cupidPlusIndexPosition++;}"
                   "cupidPlusIndex[cupidPlusIndexKey()]+='B';"
                   "var cupidLongA='"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "';var cupidLongB='"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "';var cupidLongExpected='"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "abcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghijabcdefghi"
                   "jabcdefghijabcdefghij"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "klmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrstklmnopqrs"
                   "tklmnopqrstklmnopqrst"
                   "';var cupidLongPlus=cupidLongA+cupidLongB;cupidLongA+=cupidLongB;"
                   "var cupidConcatOk=cupidConcat==='Cupid42'&&"
                   "cupidRightConcat==='7 cats'&&cupidNullConcat==='Cupidnull'&&"
                   "cupidLongPlus===cupidLongExpected&&cupidLongA===cupidLongExpected&&"
                   "cupidPlusMemberCalls===1&&cupidPlusMemberOriginal.value==='AB'&&"
                   "cupidPlusMemberOther.value==='Z'&&"
                   "cupidPlusMemberCurrent===cupidPlusMemberOther&&"
                   "cupidPlusIndexCalls===1&&cupidPlusIndexPosition===1&&"
                   "cupidPlusIndex[0]==='AB'&&cupidPlusIndex[1]==='Z';"
                   "var cupidFiniteFormat=''+4294967295==='4294967295'&&"
                   "''+1e20==='100000000000000000000'&&"
                   "''+1e-7==='1e-7';"
                   "function cupidNativeIdentity(cupidNativeValue){"
                   "return cupidNativeValue;}"
                   "var cupidNativeReturned=cupidNativeIdentity(cupidNativeProbe);"
                   "var cupidNativeCallResult=cupidNativeReturned();"
                   "var cupidNativeRoundTrip=cupidNativeCallResult===null;";
    char *bad_script = "var cupidBad=1e;";
    char *bad_hex_script = "var cupidBad=0x;";
    char *bad_binary_script = "var cupidBad=0b2;";
    char *bad_octal_script = "var cupidBad=0o8;";
    char *bad_separator_script = "var cupidBad=1__0;";
    char *bad_radix_separator_script = "var cupidBad=0x_1;";
    char *bad_fraction_separator_script = "var cupidBad=1._0;";
    char *bad_exponent_separator_script = "var cupidBad=1e_2;";
    char *bad_leading_zero_separator_script = "var cupidBad=00_1;";
    char *bad_suffix_script = "var cupidBad=12foo;";
    char *recovery_script = "var cupidRecovery=0x10+0b10+0o7+1_0===35;";
    char *pool_setup_script = "var cupidPoolObject={stable:'A'};cupidPoolObject[123]=7;"
                              "var cupidPoolArray=[];cupidPoolArray.stable=7;"
                              "var cupidPoolRhsCalls=0;function cupidPoolRhs(){"
                              "cupidPoolRhsCalls+=1;return 9;}var cupidStackTarget=1;"
                              "var cupidStackCallCount=0;function cupidStackCall(a,b){"
                              "cupidStackCallCount+=1;return a+b;}";
    char *pool_assignment_script = "cupidPoolObject[456]=cupidPoolRhs();";
    char *pool_concat_script = "cupidPoolObject.stable+='B';";
    char *pool_array_script = "cupidPoolArray.stable+=1;";
    char *pool_typeof_script = "typeof cupidStackTarget;";
    char *array_length_script = "cupidPoolArray.length=4;";
    char *array_index_boundary_script = "cupidPoolArray[2147483648]=13;"
                                        "cupidPoolArray[4294967294]=14;";
    char *pool_recovery_script = "var cupidPoolUnchanged=cupidPoolObject[456]===undefined&&"
                                 "cupidPoolObject[123]===7&&cupidPoolObject.stable==='A'&&"
                                 "cupidPoolArray.stable===8&&"
                                 "cupidPoolArray.length===4294967295&&"
                                 "cupidPoolArray[2147483648]===13&&"
                                 "cupidPoolArray[4294967294]===14&&"
                                 "cupidPoolRhsCalls===0;"
                                 "cupidPoolObject[456]=cupidPoolRhs();"
                                 "cupidPoolObject.stable+='B';"
                                 "cupidPoolArray[4294967295]=12;"
                                 "cupidPoolArray[2]=11;"
                                 "var cupidPoolRecovery=cupidPoolObject[456]===9&&"
                                 "cupidPoolObject.stable==='AB'&&cupidPoolRhsCalls===1&&"
                                 "cupidPoolArray.length===4294967295&&"
                                 "cupidPoolArray[2]===11&&"
                                 "cupidPoolArray[2147483648]===13&&"
                                 "cupidPoolArray[4294967294]===14&&"
                                 "cupidPoolArray[4294967295]===12;";
    char *stack_assignment_script = "cupidStackTarget=9;";
    char *stack_full_assignment_script = "cupidStackTarget=10;";
    char *stack_binary_script = "1+2;";
    char *stack_call_script = "cupidStackCall(1,2);";
    char *stack_var_script = "var cupidStackNew=11;";
    char *stack_recovery_script = "var cupidStackCallUnchanged=cupidStackCallCount===0;"
                                  "cupidStackTarget=9;"
                                  "var cupidStackNew=11;"
                                  "var cupidStackCallValue=cupidStackCall(5,7);"
                                  "var cupidStackRecovery=cupidStackCallUnchanged&&"
                                  "cupidStackTarget===9&&"
                                  "cupidStackNew===11&&cupidStackCallValue===12&&"
                                  "cupidStackCallCount===1;";
    double close_low = 1.0;
    double close_high = 1.0000005;
    double large_positive = 5000.0;
    double large_negative = -5000.0;
    double negative_zero = -0.0;
    double negative_zero_reciprocal = 1.0 / negative_zero;
    double number_nan = 0.0 / 0.0;
    double positive_infinity = 1.0 / 0.0;
    double negative_infinity = -1.0 / 0.0;
    double tiny_nonzero = 0.0000001;
    char nan_text[64];
    char positive_infinity_text[64];
    char negative_infinity_text[64];

    int close_ok = close_low != close_high && close_low < close_high;
    int large_ok = large_positive > 0.0 && large_negative < 0.0 && large_positive > large_negative;
    int negative_zero_ok =
        negative_zero == 0.0 && !js_number_truth(negative_zero) && negative_zero_reciprocal < 0.0;
    int nan_ok = number_nan != number_nan && !(number_nan == number_nan) && !(number_nan < 0.0) &&
                 !(number_nan > 0.0) && !(number_nan <= 0.0) && !(number_nan >= 0.0);
    int truth_ok =
        js_number_truth(tiny_nonzero) && !js_number_truth(0.0) && !js_number_truth(number_nan);
    int nan_format_ok = js_format_num(number_nan, nan_text) == 3 && b_streq(nan_text, "NaN");
    int positive_infinity_format_ok =
        js_format_num(positive_infinity, positive_infinity_text) == 8 &&
        b_streq(positive_infinity_text, "Infinity");
    int negative_infinity_format_ok =
        js_format_num(negative_infinity, negative_infinity_text) == 9 &&
        b_streq(negative_infinity_text, "-Infinity");
    int native_probe_setup_ok = 1;
    if (jsc_top == 0) {
        jsc_cur = js_scope_enter(-1);
        if (jsc_cur < 0)
            native_probe_setup_ok = 0;
    }
    int native_probe_name = js_str_intern("cupidNativeProbe", 16);
    if (native_probe_name < 0)
        native_probe_setup_ok = 0;
    int native_probe_binding = -1;
    if (native_probe_setup_ok) {
        native_probe_binding = js_lookup_binding_in_scope(0, native_probe_name, 16);
        if (native_probe_binding < 0) {
            native_probe_binding = js_binding_alloc(0, native_probe_name, 16);
        }
        if (native_probe_binding < 0)
            native_probe_setup_ok = 0;
    }
    if (native_probe_setup_ok) {
        jb_tag[native_probe_binding] = JS_VAL_NATIVE;
        jb_native_id[native_probe_binding] = JS_NATIVE_DOC_GET_ELEMENT_BY_ID;
    }
    int script_ok = js_run(script, b_strlen(script)) == 0;
    int literal_ok = script_ok && js_selftest_binding_is_true("cupidLiteral");
    int signed_exponent_ok = script_ok && js_selftest_binding_is_true("cupidSignedExp");
    int uppercase_exponent_ok = script_ok && js_selftest_binding_is_true("cupidUpperExp");
    int order_ok = script_ok && js_selftest_binding_is_true("cupidOrder");
    int divide_ok = script_ok && js_selftest_binding_is_true("cupidDivide");
    int divide_assign_ok = script_ok && js_selftest_binding_is_true("cupidDivideAssignOk");
    int script_negative_zero_ok = script_ok && js_selftest_binding_is_true("cupidNegativeZeroOk");
    int remainder_ok = script_ok && js_selftest_binding_is_true("cupidRemainderOk");
    int exponent_cap_ok = script_ok && js_selftest_binding_is_true("cupidCapOk");
    int radix_ok = script_ok && js_selftest_binding_is_true("cupidRadix");
    int separators_ok = script_ok && js_selftest_binding_is_true("cupidSeparators");
    int to_number_ok = script_ok && js_selftest_binding_is_true("cupidToNumber");
    int loose_equality_ok = script_ok && js_selftest_binding_is_true("cupidLooseEq");
    int string_order_ok = script_ok && js_selftest_binding_is_true("cupidStringOrder");
    int large_fmod_ok = script_ok && js_selftest_binding_is_true("cupidLargeFmod");
    int modulo_assign_ok = script_ok && js_selftest_binding_is_true("cupidModAssignOk");
    int string_plus_assign_ok = script_ok && js_selftest_binding_is_true("cupidConcatOk");
    int finite_format_ok = script_ok && js_selftest_binding_is_true("cupidFiniteFormat");
    int native_round_trip_ok =
        native_probe_setup_ok && script_ok && js_selftest_binding_is_true("cupidNativeRoundTrip");
    int exponent_reject_ok = js_run(bad_script, b_strlen(bad_script)) != 0;
    int hex_reject_ok = js_run(bad_hex_script, b_strlen(bad_hex_script)) != 0;
    int binary_reject_ok = js_run(bad_binary_script, b_strlen(bad_binary_script)) != 0;
    int octal_reject_ok = js_run(bad_octal_script, b_strlen(bad_octal_script)) != 0;
    int separator_reject_ok = js_run(bad_separator_script, b_strlen(bad_separator_script)) != 0;
    int radix_separator_reject_ok =
        js_run(bad_radix_separator_script, b_strlen(bad_radix_separator_script)) != 0;
    int fraction_separator_reject_ok =
        js_run(bad_fraction_separator_script, b_strlen(bad_fraction_separator_script)) != 0;
    int exponent_separator_reject_ok =
        js_run(bad_exponent_separator_script, b_strlen(bad_exponent_separator_script)) != 0;
    int leading_zero_separator_reject_ok =
        js_run(bad_leading_zero_separator_script, b_strlen(bad_leading_zero_separator_script)) != 0;
    int suffix_reject_ok = js_run(bad_suffix_script, b_strlen(bad_suffix_script)) != 0;
    int reject_ok = exponent_reject_ok && hex_reject_ok && binary_reject_ok && octal_reject_ok &&
                    separator_reject_ok && radix_separator_reject_ok &&
                    fraction_separator_reject_ok && exponent_separator_reject_ok &&
                    leading_zero_separator_reject_ok && suffix_reject_ok;
    int recovery_run_ok = js_run(recovery_script, b_strlen(recovery_script)) == 0;
    int recovery_ok = recovery_run_ok && js_selftest_binding_is_true("cupidRecovery");

    char unicode_number_text[8];
    unicode_number_text[0] = (char)0xC2;
    unicode_number_text[1] = (char)0xA0;
    unicode_number_text[2] = '4';
    unicode_number_text[3] = '2';
    unicode_number_text[4] = (char)0xEF;
    unicode_number_text[5] = (char)0xBB;
    unicode_number_text[6] = (char)0xBF;
    unicode_number_text[7] = 0;
    int unicode_number_off = js_str_intern(unicode_number_text, 7);
    jvs_top = 0;
    int unicode_whitespace_ok = 0;
    if (unicode_number_off >= 0) {
        js_push_str(unicode_number_off, 7);
        unicode_whitespace_ok = js_last_error[0] == 0 && jvs_top == 1 && js_to_number_at(0) == 42.0;
    }

    char supplementary_text[5];
    supplementary_text[0] = (char)0xF0;
    supplementary_text[1] = (char)0x90;
    supplementary_text[2] = (char)0x80;
    supplementary_text[3] = (char)0x80;
    supplementary_text[4] = 0;
    char bmp_text[4];
    bmp_text[0] = (char)0xEE;
    bmp_text[1] = (char)0x80;
    bmp_text[2] = (char)0x80;
    bmp_text[3] = 0;
    int supplementary_off = js_str_intern(supplementary_text, 4);
    int bmp_off = js_str_intern(bmp_text, 3);
    jvs_top = 0;
    int utf16_order_ok = 0;
    if (supplementary_off >= 0 && bmp_off >= 0) {
        js_push_str(supplementary_off, 4);
        js_push_str(bmp_off, 3);
        utf16_order_ok = js_last_error[0] == 0 && jvs_top == 2 && js_string_compare_at(0, 1) < 0;
    }

    int pool_setup_ok = js_run(pool_setup_script, b_strlen(pool_setup_script)) == 0;
    jtk_count = 0;
    js_last_error[0] = 0;
    int pool_assignment_root = -1;
    int pool_assignment_parse_ok =
        js_tokenize(pool_assignment_script, b_strlen(pool_assignment_script)) == 0;
    if (pool_assignment_parse_ok) {
        pool_assignment_root = js_parse();
        pool_assignment_parse_ok = pool_assignment_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int pool_concat_root = -1;
    int pool_concat_parse_ok = js_tokenize(pool_concat_script, b_strlen(pool_concat_script)) == 0;
    if (pool_concat_parse_ok) {
        pool_concat_root = js_parse();
        pool_concat_parse_ok = pool_concat_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int pool_array_root = -1;
    int pool_array_parse_ok = js_tokenize(pool_array_script, b_strlen(pool_array_script)) == 0;
    if (pool_array_parse_ok) {
        pool_array_root = js_parse();
        pool_array_parse_ok = pool_array_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int pool_typeof_root = -1;
    int pool_typeof_parse_ok = js_tokenize(pool_typeof_script, b_strlen(pool_typeof_script)) == 0;
    if (pool_typeof_parse_ok) {
        pool_typeof_root = js_parse();
        pool_typeof_parse_ok = pool_typeof_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int array_index_boundary_root = -1;
    int array_index_boundary_parse_ok =
        js_tokenize(array_index_boundary_script, b_strlen(array_index_boundary_script)) == 0;
    if (array_index_boundary_parse_ok) {
        array_index_boundary_root = js_parse();
        array_index_boundary_parse_ok = array_index_boundary_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int stack_assignment_root = -1;
    int stack_assignment_parse_ok =
        js_tokenize(stack_assignment_script, b_strlen(stack_assignment_script)) == 0;
    if (stack_assignment_parse_ok) {
        stack_assignment_root = js_parse();
        stack_assignment_parse_ok = stack_assignment_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int stack_full_assignment_root = -1;
    int stack_full_assignment_parse_ok =
        js_tokenize(stack_full_assignment_script, b_strlen(stack_full_assignment_script)) == 0;
    if (stack_full_assignment_parse_ok) {
        stack_full_assignment_root = js_parse();
        stack_full_assignment_parse_ok = stack_full_assignment_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int stack_binary_root = -1;
    int stack_binary_parse_ok =
        js_tokenize(stack_binary_script, b_strlen(stack_binary_script)) == 0;
    if (stack_binary_parse_ok) {
        stack_binary_root = js_parse();
        stack_binary_parse_ok = stack_binary_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int stack_call_root = -1;
    int stack_call_parse_ok = js_tokenize(stack_call_script, b_strlen(stack_call_script)) == 0;
    if (stack_call_parse_ok) {
        stack_call_root = js_parse();
        stack_call_parse_ok = stack_call_root >= 0 && js_last_error[0] == 0;
    }
    jtk_count = 0;
    js_last_error[0] = 0;
    int stack_var_root = -1;
    int stack_var_parse_ok = js_tokenize(stack_var_script, b_strlen(stack_var_script)) == 0;
    if (stack_var_parse_ok) {
        stack_var_root = js_parse();
        stack_var_parse_ok = stack_var_root >= 0 && js_last_error[0] == 0;
    }

    int pool_object_name = js_str_intern("cupidPoolObject", 15);
    int pool_object_binding = -1;
    if (pool_object_name >= 0) {
        pool_object_binding = js_lookup_binding(jsc_cur, pool_object_name, 15);
    }
    int pool_object_idx = -1;
    if (pool_object_binding >= 0 && jb_tag[pool_object_binding] == JS_VAL_OBJ) {
        pool_object_idx = jb_obj_idx[pool_object_binding];
    }
    int pool_array_name = js_str_intern("cupidPoolArray", 14);
    int pool_array_binding = -1;
    if (pool_array_name >= 0) {
        pool_array_binding = js_lookup_binding(jsc_cur, pool_array_name, 14);
    }
    int pool_array_idx = -1;
    if (pool_array_binding >= 0 && jb_tag[pool_array_binding] == JS_VAL_ARR) {
        pool_array_idx = jb_obj_idx[pool_array_binding];
    }
    int pool_stable_key = js_str_intern("stable", 6);
    int pool_dom_key = js_str_intern("tagName", 7);
    int pool_saved_pos = js_str_pool_pos;
    int pool_saved_stack = jvs_top;
    int pool_saved_prop_count = jp_count;
    int pool_saved_first_prop = -1;
    int pool_saved_array_first_prop = -1;
    unsigned int pool_saved_array_length = 0u;
    if (pool_object_idx >= 0) {
        pool_saved_first_prop = jobj_first_prop[pool_object_idx];
    }
    if (pool_array_idx >= 0) {
        pool_saved_array_first_prop = jobj_first_prop[pool_array_idx];
        pool_saved_array_length = jobj_arr_len[pool_array_idx];
    }
    int pool_fill = pool_saved_pos;
    while (pool_fill < JS_STR_POOL - 1) {
        js_str_pool[pool_fill] = 'x';
        pool_fill = pool_fill + 1;
    }
    js_str_pool[JS_STR_POOL - 1] = 0;
    js_str_pool_pos = JS_STR_POOL;
    js_last_error[0] = 0;
    int pool_embedded_boundary_result =
        js_str_intern(js_str_pool + pool_saved_pos, JS_STR_POOL - pool_saved_pos);
    int pool_embedded_boundary_ok = pool_embedded_boundary_result < 0 &&
                                    b_streq(js_last_error, "js: string pool full") &&
                                    js_str_pool_pos == JS_STR_POOL;
    js_last_error[0] = 0;
    if (pool_concat_parse_ok) {
        js_exec_program(pool_concat_root);
    }
    int pool_concat_reject_ok = b_streq(js_last_error, "js: string pool full");
    int pool_concat_stack_ok = jvs_top == pool_saved_stack;
    int pool_concat_property_ok = pool_object_idx >= 0 && pool_saved_prop_count == jp_count &&
                                  pool_saved_first_prop == jobj_first_prop[pool_object_idx];
    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    if (pool_assignment_parse_ok) {
        js_exec_program(pool_assignment_root);
    }
    int pool_assignment_reject_ok = b_streq(js_last_error, "js: string pool full");
    int pool_assignment_stack_ok = jvs_top == pool_saved_stack;
    int pool_assignment_property_ok = pool_object_idx >= 0 && pool_saved_prop_count == jp_count &&
                                      pool_saved_first_prop == jobj_first_prop[pool_object_idx];

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    if (pool_array_parse_ok) {
        js_exec_program(pool_array_root);
    }
    int pool_array_existing_key_ok =
        js_last_error[0] == 0 && jvs_top == pool_saved_stack && pool_array_idx >= 0 &&
        pool_saved_prop_count == jp_count &&
        pool_saved_array_first_prop == jobj_first_prop[pool_array_idx] &&
        pool_saved_array_length == jobj_arr_len[pool_array_idx];
    int pool_array_stable_property = -1;
    if (pool_array_idx >= 0 && pool_stable_key >= 0) {
        pool_array_stable_property = js_obj_find_prop(pool_array_idx, pool_stable_key, 6);
    }
    pool_array_existing_key_ok = pool_array_existing_key_ok && pool_array_stable_property >= 0 &&
                                 jp_tag[pool_array_stable_property] == JS_VAL_NUM &&
                                 jp_num[pool_array_stable_property] == 8.0;

    jtk_count = 0;
    js_last_error[0] = 0;
    int pool_lexer_reject_ok = js_tokenize("cupidPoolFreshIdentifier", 24) != 0 &&
                               b_streq(js_last_error, "js: string pool full") && jtk_count == 0;

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    if (pool_typeof_parse_ok) {
        js_exec_program(pool_typeof_root);
    }
    int pool_typeof_reject_ok =
        b_streq(js_last_error, "js: string pool full") && jvs_top == pool_saved_stack;

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    int pool_saved_dom_tag = n_tag[0];
    n_tag[0] = T_DIV;
    if (pool_dom_key >= 0)
        jsd_dom_member_get(0, pool_dom_key, 7);
    n_tag[0] = pool_saved_dom_tag;
    int pool_dom_reject_ok =
        b_streq(js_last_error, "js: string pool full") && jvs_top == pool_saved_stack;

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    if (array_index_boundary_parse_ok) {
        js_exec_program(array_index_boundary_root);
    }
    int array_index_boundary_reject_ok =
        b_streq(js_last_error, "js: string pool full") && jvs_top == pool_saved_stack &&
        pool_array_idx >= 0 && jobj_arr_len[pool_array_idx] == pool_saved_array_length &&
        jp_count == pool_saved_prop_count &&
        jobj_first_prop[pool_array_idx] == pool_saved_array_first_prop;

    js_str_pool_pos = pool_saved_pos;
    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    jtk_count = 0;
    int array_length_root = -1;
    int array_length_parse_ok =
        js_tokenize(array_length_script, b_strlen(array_length_script)) == 0;
    if (array_length_parse_ok) {
        array_length_root = js_parse();
        array_length_parse_ok = array_length_root >= 0 && js_last_error[0] == 0;
    }
    js_last_error[0] = 0;
    if (array_length_parse_ok) {
        js_exec_program(array_length_root);
    }
    int array_length_reject_ok =
        b_streq(js_last_error, "js: array length assignment unsupported") &&
        jvs_top == pool_saved_stack && pool_array_idx >= 0 &&
        jobj_arr_len[pool_array_idx] == pool_saved_array_length &&
        jp_count == pool_saved_prop_count &&
        jobj_first_prop[pool_array_idx] == pool_saved_array_first_prop;

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    if (array_index_boundary_parse_ok) {
        js_exec_program(array_index_boundary_root);
    }
    int array_index_boundary_recovery_ok =
        js_last_error[0] == 0 && jvs_top == pool_saved_stack && pool_array_idx >= 0 &&
        jobj_arr_len[pool_array_idx] == 4294967295u && jp_count == pool_saved_prop_count + 2;

    jvs_top = pool_saved_stack;
    js_last_error[0] = 0;
    int pool_recovery_run_ok = js_run(pool_recovery_script, b_strlen(pool_recovery_script)) == 0;
    int pool_assignment_unchanged_ok =
        pool_recovery_run_ok && js_selftest_binding_is_true("cupidPoolUnchanged");
    int pool_assignment_recovery_ok =
        pool_recovery_run_ok && js_selftest_binding_is_true("cupidPoolRecovery");
    int concat_pool_reject_ok = pool_setup_ok && pool_concat_parse_ok && pool_concat_reject_ok &&
                                pool_concat_stack_ok && pool_concat_property_ok &&
                                pool_assignment_unchanged_ok && pool_assignment_recovery_ok;
    int index_key_pool_reject_ok = pool_setup_ok && pool_assignment_parse_ok &&
                                   pool_assignment_reject_ok && pool_assignment_stack_ok &&
                                   pool_assignment_property_ok && pool_assignment_unchanged_ok &&
                                   pool_assignment_recovery_ok;
    int pool_intern_boundary_ok =
        pool_setup_ok && pool_array_parse_ok && pool_typeof_parse_ok &&
        pool_array_existing_key_ok && pool_lexer_reject_ok && pool_typeof_reject_ok &&
        pool_dom_reject_ok && pool_embedded_boundary_ok && array_length_parse_ok &&
        array_length_reject_ok && array_index_boundary_parse_ok && array_index_boundary_reject_ok &&
        array_index_boundary_recovery_ok;

    int stack_target_name = js_str_intern("cupidStackTarget", 16);
    int stack_target_binding = -1;
    if (stack_target_name >= 0) {
        stack_target_binding = js_lookup_binding(jsc_cur, stack_target_name, 16);
    }
    int stack_call_count_name = js_str_intern("cupidStackCallCount", 19);
    int stack_call_count_binding = -1;
    if (stack_call_count_name >= 0) {
        stack_call_count_binding = js_lookup_binding(jsc_cur, stack_call_count_name, 19);
    }
    int stack_new_name = js_str_intern("cupidStackNew", 13);
    int stack_saved_top = jvs_top;
    jvs_top = MAX_JS_VS - 1;
    js_last_error[0] = 0;
    if (stack_assignment_parse_ok) {
        js_exec_program(stack_assignment_root);
    }
    int stack_assignment_reject_ok = b_streq(js_last_error, "js: value stack overflow");
    int stack_assignment_balanced_ok = jvs_top == MAX_JS_VS - 1;
    int stack_assignment_unchanged_ok = stack_target_binding >= 0 &&
                                        jb_tag[stack_target_binding] == JS_VAL_NUM &&
                                        jb_num[stack_target_binding] == 1.0;

    jvs_top = MAX_JS_VS;
    js_last_error[0] = 0;
    if (stack_full_assignment_parse_ok) {
        js_exec_program(stack_full_assignment_root);
    }
    int stack_full_assignment_reject_ok = b_streq(js_last_error, "js: value stack overflow");
    int stack_full_assignment_balanced_ok = jvs_top == MAX_JS_VS;
    int stack_full_assignment_unchanged_ok = stack_target_binding >= 0 &&
                                             jb_tag[stack_target_binding] == JS_VAL_NUM &&
                                             jb_num[stack_target_binding] == 1.0;

    jvs_top = MAX_JS_VS - 1;
    js_last_error[0] = 0;
    if (stack_binary_parse_ok) {
        js_exec_program(stack_binary_root);
    }
    int stack_binary_reject_ok = b_streq(js_last_error, "js: value stack overflow");
    int stack_binary_balanced_ok = jvs_top == MAX_JS_VS - 1;

    jvs_top = MAX_JS_VS - 2;
    js_last_error[0] = 0;
    if (stack_call_parse_ok) {
        js_exec_program(stack_call_root);
    }
    int stack_call_reject_ok = b_streq(js_last_error, "js: value stack overflow");
    int stack_call_balanced_ok = jvs_top == MAX_JS_VS - 2;
    int stack_call_unchanged_ok = stack_call_count_binding >= 0 &&
                                  jb_tag[stack_call_count_binding] == JS_VAL_NUM &&
                                  jb_num[stack_call_count_binding] == 0.0;

    jvs_top = MAX_JS_VS;
    js_last_error[0] = 0;
    if (stack_var_parse_ok) {
        js_exec_program(stack_var_root);
    }
    int stack_var_reject_ok = b_streq(js_last_error, "js: value stack overflow");
    int stack_var_balanced_ok = jvs_top == MAX_JS_VS;
    int stack_new_binding = -1;
    if (stack_new_name >= 0) {
        stack_new_binding = js_lookup_binding(jsc_cur, stack_new_name, 13);
    }
    int stack_var_unchanged_ok = stack_new_binding < 0 || jb_tag[stack_new_binding] == JS_VAL_UNDEF;

    jvs_top = stack_saved_top;
    js_last_error[0] = 0;
    int stack_recovery_run_ok = js_run(stack_recovery_script, b_strlen(stack_recovery_script)) == 0;
    int stack_assignment_recovery_ok =
        stack_recovery_run_ok && js_selftest_binding_is_true("cupidStackRecovery");

    negative_zero_ok = negative_zero_ok && script_negative_zero_ok;
    to_number_ok = to_number_ok && unicode_whitespace_ok;
    string_order_ok = string_order_ok && utf16_order_ok;
    string_plus_assign_ok = string_plus_assign_ok && finite_format_ok && concat_pool_reject_ok;
    reject_ok = reject_ok && index_key_pool_reject_ok && pool_intern_boundary_ok &&
                stack_assignment_parse_ok && stack_assignment_reject_ok &&
                stack_assignment_balanced_ok && stack_assignment_unchanged_ok &&
                stack_full_assignment_parse_ok && stack_full_assignment_reject_ok &&
                stack_full_assignment_balanced_ok && stack_full_assignment_unchanged_ok &&
                stack_binary_parse_ok && stack_binary_reject_ok && stack_binary_balanced_ok &&
                stack_call_parse_ok && stack_call_reject_ok && stack_call_balanced_ok &&
                stack_call_unchanged_ok && stack_var_parse_ok && stack_var_reject_ok &&
                stack_var_balanced_ok && stack_var_unchanged_ok;
    recovery_ok = recovery_ok && pool_assignment_recovery_ok && stack_assignment_recovery_ok &&
                  native_round_trip_ok;
    if (close_ok && large_ok && negative_zero_ok && nan_ok && truth_ok && nan_format_ok &&
        positive_infinity_format_ok && negative_infinity_format_ok && literal_ok &&
        signed_exponent_ok && uppercase_exponent_ok && order_ok && divide_ok && divide_assign_ok &&
        remainder_ok && exponent_cap_ok && radix_ok && separators_ok && to_number_ok &&
        loose_equality_ok && string_order_ok && large_fmod_ok && modulo_assign_ok &&
        string_plus_assign_ok && reject_ok && recovery_ok) {
        serial_printf("[browser-js-number] PASS close=%d large=%d negzero=%d nan=%d "
                      "truth=%d nanformat=%d posinfformat=%d neginfformat=%d literal=%d "
                      "signedexp=%d upperexp=%d order=%d divide=%d divideassign=%d "
                      "remainder=%d expcap=%d radix=%d separators=%d tonumber=%d "
                      "looseeq=%d stringrel=%d largefmod=%d modassign=%d "
                      "strplusassign=%d reject=%d recovery=%d\n",
                      close_ok, large_ok, negative_zero_ok, nan_ok, truth_ok, nan_format_ok,
                      positive_infinity_format_ok, negative_infinity_format_ok, literal_ok,
                      signed_exponent_ok, uppercase_exponent_ok, order_ok, divide_ok,
                      divide_assign_ok, remainder_ok, exponent_cap_ok, radix_ok, separators_ok,
                      to_number_ok, loose_equality_ok, string_order_ok, large_fmod_ok,
                      modulo_assign_ok, string_plus_assign_ok, reject_ok, recovery_ok);
    } else {
        serial_printf("[browser-js-number] FAIL close=%d large=%d negzero=%d nan=%d "
                      "truth=%d nanformat=%d posinfformat=%d neginfformat=%d literal=%d "
                      "signedexp=%d upperexp=%d order=%d divide=%d divideassign=%d "
                      "remainder=%d expcap=%d radix=%d separators=%d tonumber=%d "
                      "looseeq=%d stringrel=%d largefmod=%d modassign=%d "
                      "strplusassign=%d reject=%d recovery=%d\n",
                      close_ok, large_ok, negative_zero_ok, nan_ok, truth_ok, nan_format_ok,
                      positive_infinity_format_ok, negative_infinity_format_ok, literal_ok,
                      signed_exponent_ok, uppercase_exponent_ok, order_ok, divide_ok,
                      divide_assign_ok, remainder_ok, exponent_cap_ok, radix_ok, separators_ok,
                      to_number_ok, loose_equality_ok, string_order_ok, large_fmod_ok,
                      modulo_assign_ok, string_plus_assign_ok, reject_ok, recovery_ok);
    }
}
