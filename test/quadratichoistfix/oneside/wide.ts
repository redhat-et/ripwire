// ONESIDE-SEEN-BITMAP fixture: 80 one-sided callers of sink_left_value, every one of them the same
// hop distance from it, so the shortest-path walk builds a single level 80 wide. The dedup the
// hoist replaced was a scan of that growing level PER EDGE — O( edges x level width ). The shape
// is the one-side rule's own trigger: two sinks with a common caller, and one side with many.
export function sink_left_value(n: number): number {
    return n;
}
export function sink_right_value(n: number): number {
    return n + 1;
}
export function sink_left_right_driver(n: number): number {
    return sink_left_value(n) + sink_right_value(n);
}
export function sink_left_only_00(n: number): number {
    return sink_left_value(n + 0);
}
export function sink_left_only_01(n: number): number {
    return sink_left_value(n + 1);
}
export function sink_left_only_02(n: number): number {
    return sink_left_value(n + 2);
}
export function sink_left_only_03(n: number): number {
    return sink_left_value(n + 3);
}
export function sink_left_only_04(n: number): number {
    return sink_left_value(n + 4);
}
export function sink_left_only_05(n: number): number {
    return sink_left_value(n + 5);
}
export function sink_left_only_06(n: number): number {
    return sink_left_value(n + 6);
}
export function sink_left_only_07(n: number): number {
    return sink_left_value(n + 7);
}
export function sink_left_only_08(n: number): number {
    return sink_left_value(n + 8);
}
export function sink_left_only_09(n: number): number {
    return sink_left_value(n + 9);
}
export function sink_left_only_10(n: number): number {
    return sink_left_value(n + 10);
}
export function sink_left_only_11(n: number): number {
    return sink_left_value(n + 11);
}
export function sink_left_only_12(n: number): number {
    return sink_left_value(n + 12);
}
export function sink_left_only_13(n: number): number {
    return sink_left_value(n + 13);
}
export function sink_left_only_14(n: number): number {
    return sink_left_value(n + 14);
}
export function sink_left_only_15(n: number): number {
    return sink_left_value(n + 15);
}
export function sink_left_only_16(n: number): number {
    return sink_left_value(n + 16);
}
export function sink_left_only_17(n: number): number {
    return sink_left_value(n + 17);
}
export function sink_left_only_18(n: number): number {
    return sink_left_value(n + 18);
}
export function sink_left_only_19(n: number): number {
    return sink_left_value(n + 19);
}
export function sink_left_only_20(n: number): number {
    return sink_left_value(n + 20);
}
export function sink_left_only_21(n: number): number {
    return sink_left_value(n + 21);
}
export function sink_left_only_22(n: number): number {
    return sink_left_value(n + 22);
}
export function sink_left_only_23(n: number): number {
    return sink_left_value(n + 23);
}
export function sink_left_only_24(n: number): number {
    return sink_left_value(n + 24);
}
export function sink_left_only_25(n: number): number {
    return sink_left_value(n + 25);
}
export function sink_left_only_26(n: number): number {
    return sink_left_value(n + 26);
}
export function sink_left_only_27(n: number): number {
    return sink_left_value(n + 27);
}
export function sink_left_only_28(n: number): number {
    return sink_left_value(n + 28);
}
export function sink_left_only_29(n: number): number {
    return sink_left_value(n + 29);
}
export function sink_left_only_30(n: number): number {
    return sink_left_value(n + 30);
}
export function sink_left_only_31(n: number): number {
    return sink_left_value(n + 31);
}
export function sink_left_only_32(n: number): number {
    return sink_left_value(n + 32);
}
export function sink_left_only_33(n: number): number {
    return sink_left_value(n + 33);
}
export function sink_left_only_34(n: number): number {
    return sink_left_value(n + 34);
}
export function sink_left_only_35(n: number): number {
    return sink_left_value(n + 35);
}
export function sink_left_only_36(n: number): number {
    return sink_left_value(n + 36);
}
export function sink_left_only_37(n: number): number {
    return sink_left_value(n + 37);
}
export function sink_left_only_38(n: number): number {
    return sink_left_value(n + 38);
}
export function sink_left_only_39(n: number): number {
    return sink_left_value(n + 39);
}
export function sink_left_only_40(n: number): number {
    return sink_left_value(n + 40);
}
export function sink_left_only_41(n: number): number {
    return sink_left_value(n + 41);
}
export function sink_left_only_42(n: number): number {
    return sink_left_value(n + 42);
}
export function sink_left_only_43(n: number): number {
    return sink_left_value(n + 43);
}
export function sink_left_only_44(n: number): number {
    return sink_left_value(n + 44);
}
export function sink_left_only_45(n: number): number {
    return sink_left_value(n + 45);
}
export function sink_left_only_46(n: number): number {
    return sink_left_value(n + 46);
}
export function sink_left_only_47(n: number): number {
    return sink_left_value(n + 47);
}
export function sink_left_only_48(n: number): number {
    return sink_left_value(n + 48);
}
export function sink_left_only_49(n: number): number {
    return sink_left_value(n + 49);
}
export function sink_left_only_50(n: number): number {
    return sink_left_value(n + 50);
}
export function sink_left_only_51(n: number): number {
    return sink_left_value(n + 51);
}
export function sink_left_only_52(n: number): number {
    return sink_left_value(n + 52);
}
export function sink_left_only_53(n: number): number {
    return sink_left_value(n + 53);
}
export function sink_left_only_54(n: number): number {
    return sink_left_value(n + 54);
}
export function sink_left_only_55(n: number): number {
    return sink_left_value(n + 55);
}
export function sink_left_only_56(n: number): number {
    return sink_left_value(n + 56);
}
export function sink_left_only_57(n: number): number {
    return sink_left_value(n + 57);
}
export function sink_left_only_58(n: number): number {
    return sink_left_value(n + 58);
}
export function sink_left_only_59(n: number): number {
    return sink_left_value(n + 59);
}
export function sink_left_only_60(n: number): number {
    return sink_left_value(n + 60);
}
export function sink_left_only_61(n: number): number {
    return sink_left_value(n + 61);
}
export function sink_left_only_62(n: number): number {
    return sink_left_value(n + 62);
}
export function sink_left_only_63(n: number): number {
    return sink_left_value(n + 63);
}
export function sink_left_only_64(n: number): number {
    return sink_left_value(n + 64);
}
export function sink_left_only_65(n: number): number {
    return sink_left_value(n + 65);
}
export function sink_left_only_66(n: number): number {
    return sink_left_value(n + 66);
}
export function sink_left_only_67(n: number): number {
    return sink_left_value(n + 67);
}
export function sink_left_only_68(n: number): number {
    return sink_left_value(n + 68);
}
export function sink_left_only_69(n: number): number {
    return sink_left_value(n + 69);
}
export function sink_left_only_70(n: number): number {
    return sink_left_value(n + 70);
}
export function sink_left_only_71(n: number): number {
    return sink_left_value(n + 71);
}
export function sink_left_only_72(n: number): number {
    return sink_left_value(n + 72);
}
export function sink_left_only_73(n: number): number {
    return sink_left_value(n + 73);
}
export function sink_left_only_74(n: number): number {
    return sink_left_value(n + 74);
}
export function sink_left_only_75(n: number): number {
    return sink_left_value(n + 75);
}
export function sink_left_only_76(n: number): number {
    return sink_left_value(n + 76);
}
export function sink_left_only_77(n: number): number {
    return sink_left_value(n + 77);
}
export function sink_left_only_78(n: number): number {
    return sink_left_value(n + 78);
}
export function sink_left_only_79(n: number): number {
    return sink_left_value(n + 79);
}
export function sink_left_only_outer(n: number): number {
    let t = 0;
    t += sink_left_only_00(n);
    t += sink_left_only_01(n);
    t += sink_left_only_02(n);
    t += sink_left_only_03(n);
    t += sink_left_only_04(n);
    t += sink_left_only_05(n);
    t += sink_left_only_06(n);
    t += sink_left_only_07(n);
    t += sink_left_only_08(n);
    t += sink_left_only_09(n);
    t += sink_left_only_10(n);
    t += sink_left_only_11(n);
    t += sink_left_only_12(n);
    t += sink_left_only_13(n);
    t += sink_left_only_14(n);
    t += sink_left_only_15(n);
    t += sink_left_only_16(n);
    t += sink_left_only_17(n);
    t += sink_left_only_18(n);
    t += sink_left_only_19(n);
    t += sink_left_only_20(n);
    t += sink_left_only_21(n);
    t += sink_left_only_22(n);
    t += sink_left_only_23(n);
    t += sink_left_only_24(n);
    t += sink_left_only_25(n);
    t += sink_left_only_26(n);
    t += sink_left_only_27(n);
    t += sink_left_only_28(n);
    t += sink_left_only_29(n);
    t += sink_left_only_30(n);
    t += sink_left_only_31(n);
    t += sink_left_only_32(n);
    t += sink_left_only_33(n);
    t += sink_left_only_34(n);
    t += sink_left_only_35(n);
    t += sink_left_only_36(n);
    t += sink_left_only_37(n);
    t += sink_left_only_38(n);
    t += sink_left_only_39(n);
    t += sink_left_only_40(n);
    t += sink_left_only_41(n);
    t += sink_left_only_42(n);
    t += sink_left_only_43(n);
    t += sink_left_only_44(n);
    t += sink_left_only_45(n);
    t += sink_left_only_46(n);
    t += sink_left_only_47(n);
    t += sink_left_only_48(n);
    t += sink_left_only_49(n);
    t += sink_left_only_50(n);
    t += sink_left_only_51(n);
    t += sink_left_only_52(n);
    t += sink_left_only_53(n);
    t += sink_left_only_54(n);
    t += sink_left_only_55(n);
    t += sink_left_only_56(n);
    t += sink_left_only_57(n);
    t += sink_left_only_58(n);
    t += sink_left_only_59(n);
    t += sink_left_only_60(n);
    t += sink_left_only_61(n);
    t += sink_left_only_62(n);
    t += sink_left_only_63(n);
    t += sink_left_only_64(n);
    t += sink_left_only_65(n);
    t += sink_left_only_66(n);
    t += sink_left_only_67(n);
    t += sink_left_only_68(n);
    t += sink_left_only_69(n);
    t += sink_left_only_70(n);
    t += sink_left_only_71(n);
    t += sink_left_only_72(n);
    t += sink_left_only_73(n);
    t += sink_left_only_74(n);
    t += sink_left_only_75(n);
    t += sink_left_only_76(n);
    t += sink_left_only_77(n);
    t += sink_left_only_78(n);
    t += sink_left_only_79(n);
    return t;
}
