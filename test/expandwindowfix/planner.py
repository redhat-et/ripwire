# expandwindowfix: the long Python function (indent-structured, no braces).

def long_planner(items, limit):
    step1 = len(items) + 1
    step2 = len(items) + 2
    step3 = len(items) + 3
    step4 = len(items) + 4
    step5 = len(items) + 5
    step6 = len(items) + 6
    step7 = len(items) + 7
    step8 = len(items) + 8
    step9 = len(items) + 9
    step10 = len(items) + 10
    step11 = len(items) + 11
    step12 = len(items) + 12
    step13 = len(items) + 13
    step14 = len(items) + 14
    step15 = len(items) + 15
    step16 = len(items) + 16
    step17 = len(items) + 17
    step18 = len(items) + 18
    step19 = len(items) + 19
    step20 = len(items) + 20
    step21 = len(items) + 21
    step22 = len(items) + 22
    step23 = len(items) + 23
    step24 = len(items) + 24
    step25 = len(items) + 25
    step26 = len(items) + 26
    step27 = len(items) + 27
    step28 = len(items) + 28
    step29 = len(items) + 29
    step30 = len(items) + 30
    step31 = len(items) + 31
    step32 = len(items) + 32
    step33 = len(items) + 33
    step34 = len(items) + 34
    step35 = len(items) + 35
    step36 = len(items) + 36
    step37 = len(items) + 37
    step38 = len(items) + 38
    total = 0
    if limit == 1:
        total += step2 * 1
        total += step3 * 2
        total += step4 * 3
        total += step5 * 4
        total += step6 * 5
        total += step7 * 6
        return total + 1
    if limit == 2:
        total += step3 * 1
        total += step5 * 2
        total += step7 * 3
        total += step9 * 4
        total += step11 * 5
        total += step13 * 6
        return total + 2
    if limit == 3:
        total += step4 * 1
        total += step7 * 2
        total += step10 * 3
        total += step13 * 4
        total += step16 * 5
        total += step19 * 6
        return total + 3
    if limit == 4:
        total += step5 * 1
        total += step9 * 2
        total += step13 * 3
        total += step17 * 4
        total += step21 * 5
        total += step25 * 6
        return total + 4
    if limit == 5:
        total += step6 * 1
        total += step11 * 2
        total += step16 * 3
        total += step21 * 4
        total += step26 * 5
        total += step31 * 6
        return total + 5
    if limit == 6:
        total += step7 * 1
        total += step13 * 2
        total += step19 * 3
        total += step25 * 4
        total += step31 * 5
        total += step37 * 6
        return total + 6
    if limit == 7:
        total += step8 * 1
        total += step15 * 2
        total += step22 * 3
        total += step29 * 4
        total += step36 * 5
        total += step5 * 6
        return total + 7
    for item in items:
        total += item * 1
        total += item * 2
        total += item * 3
        total += item * 4
        total += item * 5
    return total


# filler: the file is several times the body, so the bundle (not the whole file) is the cheaper serving
def filler_1(v):
    v = v * 1 + 1
    v = v * 1 + 2
    v = v * 1 + 3
    v = v * 1 + 4
    v = v * 1 + 5
    v = v * 1 + 6
    v = v * 1 + 7
    v = v * 1 + 8
    v = v * 1 + 9
    v = v * 1 + 10
    v = v * 1 + 11
    v = v * 1 + 12
    return v

def filler_2(v):
    v = v * 2 + 1
    v = v * 2 + 2
    v = v * 2 + 3
    v = v * 2 + 4
    v = v * 2 + 5
    v = v * 2 + 6
    v = v * 2 + 7
    v = v * 2 + 8
    v = v * 2 + 9
    v = v * 2 + 10
    v = v * 2 + 11
    v = v * 2 + 12
    return v

def filler_3(v):
    v = v * 3 + 1
    v = v * 3 + 2
    v = v * 3 + 3
    v = v * 3 + 4
    v = v * 3 + 5
    v = v * 3 + 6
    v = v * 3 + 7
    v = v * 3 + 8
    v = v * 3 + 9
    v = v * 3 + 10
    v = v * 3 + 11
    v = v * 3 + 12
    return v

def filler_4(v):
    v = v * 4 + 1
    v = v * 4 + 2
    v = v * 4 + 3
    v = v * 4 + 4
    v = v * 4 + 5
    v = v * 4 + 6
    v = v * 4 + 7
    v = v * 4 + 8
    v = v * 4 + 9
    v = v * 4 + 10
    v = v * 4 + 11
    v = v * 4 + 12
    return v

def filler_5(v):
    v = v * 5 + 1
    v = v * 5 + 2
    v = v * 5 + 3
    v = v * 5 + 4
    v = v * 5 + 5
    v = v * 5 + 6
    v = v * 5 + 7
    v = v * 5 + 8
    v = v * 5 + 9
    v = v * 5 + 10
    v = v * 5 + 11
    v = v * 5 + 12
    return v

def filler_6(v):
    v = v * 6 + 1
    v = v * 6 + 2
    v = v * 6 + 3
    v = v * 6 + 4
    v = v * 6 + 5
    v = v * 6 + 6
    v = v * 6 + 7
    v = v * 6 + 8
    v = v * 6 + 9
    v = v * 6 + 10
    v = v * 6 + 11
    v = v * 6 + 12
    return v

def filler_7(v):
    v = v * 7 + 1
    v = v * 7 + 2
    v = v * 7 + 3
    v = v * 7 + 4
    v = v * 7 + 5
    v = v * 7 + 6
    v = v * 7 + 7
    v = v * 7 + 8
    v = v * 7 + 9
    v = v * 7 + 10
    v = v * 7 + 11
    v = v * 7 + 12
    return v

def filler_8(v):
    v = v * 8 + 1
    v = v * 8 + 2
    v = v * 8 + 3
    v = v * 8 + 4
    v = v * 8 + 5
    v = v * 8 + 6
    v = v * 8 + 7
    v = v * 8 + 8
    v = v * 8 + 9
    v = v * 8 + 10
    v = v * 8 + 11
    v = v * 8 + 12
    return v

def filler_9(v):
    v = v * 9 + 1
    v = v * 9 + 2
    v = v * 9 + 3
    v = v * 9 + 4
    v = v * 9 + 5
    v = v * 9 + 6
    v = v * 9 + 7
    v = v * 9 + 8
    v = v * 9 + 9
    v = v * 9 + 10
    v = v * 9 + 11
    v = v * 9 + 12
    return v

def filler_10(v):
    v = v * 10 + 1
    v = v * 10 + 2
    v = v * 10 + 3
    v = v * 10 + 4
    v = v * 10 + 5
    v = v * 10 + 6
    v = v * 10 + 7
    v = v * 10 + 8
    v = v * 10 + 9
    v = v * 10 + 10
    v = v * 10 + 11
    v = v * 10 + 12
    return v

def filler_11(v):
    v = v * 11 + 1
    v = v * 11 + 2
    v = v * 11 + 3
    v = v * 11 + 4
    v = v * 11 + 5
    v = v * 11 + 6
    v = v * 11 + 7
    v = v * 11 + 8
    v = v * 11 + 9
    v = v * 11 + 10
    v = v * 11 + 11
    v = v * 11 + 12
    return v

def filler_12(v):
    v = v * 12 + 1
    v = v * 12 + 2
    v = v * 12 + 3
    v = v * 12 + 4
    v = v * 12 + 5
    v = v * 12 + 6
    v = v * 12 + 7
    v = v * 12 + 8
    v = v * 12 + 9
    v = v * 12 + 10
    v = v * 12 + 11
    v = v * 12 + 12
    return v

def filler_13(v):
    v = v * 13 + 1
    v = v * 13 + 2
    v = v * 13 + 3
    v = v * 13 + 4
    v = v * 13 + 5
    v = v * 13 + 6
    v = v * 13 + 7
    v = v * 13 + 8
    v = v * 13 + 9
    v = v * 13 + 10
    v = v * 13 + 11
    v = v * 13 + 12
    return v

def filler_14(v):
    v = v * 14 + 1
    v = v * 14 + 2
    v = v * 14 + 3
    v = v * 14 + 4
    v = v * 14 + 5
    v = v * 14 + 6
    v = v * 14 + 7
    v = v * 14 + 8
    v = v * 14 + 9
    v = v * 14 + 10
    v = v * 14 + 11
    v = v * 14 + 12
    return v

def filler_15(v):
    v = v * 15 + 1
    v = v * 15 + 2
    v = v * 15 + 3
    v = v * 15 + 4
    v = v * 15 + 5
    v = v * 15 + 6
    v = v * 15 + 7
    v = v * 15 + 8
    v = v * 15 + 9
    v = v * 15 + 10
    v = v * 15 + 11
    v = v * 15 + 12
    return v

def filler_16(v):
    v = v * 16 + 1
    v = v * 16 + 2
    v = v * 16 + 3
    v = v * 16 + 4
    v = v * 16 + 5
    v = v * 16 + 6
    v = v * 16 + 7
    v = v * 16 + 8
    v = v * 16 + 9
    v = v * 16 + 10
    v = v * 16 + 11
    v = v * 16 + 12
    return v

def filler_17(v):
    v = v * 17 + 1
    v = v * 17 + 2
    v = v * 17 + 3
    v = v * 17 + 4
    v = v * 17 + 5
    v = v * 17 + 6
    v = v * 17 + 7
    v = v * 17 + 8
    v = v * 17 + 9
    v = v * 17 + 10
    v = v * 17 + 11
    v = v * 17 + 12
    return v

def filler_18(v):
    v = v * 18 + 1
    v = v * 18 + 2
    v = v * 18 + 3
    v = v * 18 + 4
    v = v * 18 + 5
    v = v * 18 + 6
    v = v * 18 + 7
    v = v * 18 + 8
    v = v * 18 + 9
    v = v * 18 + 10
    v = v * 18 + 11
    v = v * 18 + 12
    return v

def filler_19(v):
    v = v * 19 + 1
    v = v * 19 + 2
    v = v * 19 + 3
    v = v * 19 + 4
    v = v * 19 + 5
    v = v * 19 + 6
    v = v * 19 + 7
    v = v * 19 + 8
    v = v * 19 + 9
    v = v * 19 + 10
    v = v * 19 + 11
    v = v * 19 + 12
    return v

def filler_20(v):
    v = v * 20 + 1
    v = v * 20 + 2
    v = v * 20 + 3
    v = v * 20 + 4
    v = v * 20 + 5
    v = v * 20 + 6
    v = v * 20 + 7
    v = v * 20 + 8
    v = v * 20 + 9
    v = v * 20 + 10
    v = v * 20 + 11
    v = v * 20 + 12
    return v

def filler_21(v):
    v = v * 21 + 1
    v = v * 21 + 2
    v = v * 21 + 3
    v = v * 21 + 4
    v = v * 21 + 5
    v = v * 21 + 6
    v = v * 21 + 7
    v = v * 21 + 8
    v = v * 21 + 9
    v = v * 21 + 10
    v = v * 21 + 11
    v = v * 21 + 12
    return v

def filler_22(v):
    v = v * 22 + 1
    v = v * 22 + 2
    v = v * 22 + 3
    v = v * 22 + 4
    v = v * 22 + 5
    v = v * 22 + 6
    v = v * 22 + 7
    v = v * 22 + 8
    v = v * 22 + 9
    v = v * 22 + 10
    v = v * 22 + 11
    v = v * 22 + 12
    return v

def filler_23(v):
    v = v * 23 + 1
    v = v * 23 + 2
    v = v * 23 + 3
    v = v * 23 + 4
    v = v * 23 + 5
    v = v * 23 + 6
    v = v * 23 + 7
    v = v * 23 + 8
    v = v * 23 + 9
    v = v * 23 + 10
    v = v * 23 + 11
    v = v * 23 + 12
    return v

def filler_24(v):
    v = v * 24 + 1
    v = v * 24 + 2
    v = v * 24 + 3
    v = v * 24 + 4
    v = v * 24 + 5
    v = v * 24 + 6
    v = v * 24 + 7
    v = v * 24 + 8
    v = v * 24 + 9
    v = v * 24 + 10
    v = v * 24 + 11
    v = v * 24 + 12
    return v

def filler_25(v):
    v = v * 25 + 1
    v = v * 25 + 2
    v = v * 25 + 3
    v = v * 25 + 4
    v = v * 25 + 5
    v = v * 25 + 6
    v = v * 25 + 7
    v = v * 25 + 8
    v = v * 25 + 9
    v = v * 25 + 10
    v = v * 25 + 11
    v = v * 25 + 12
    return v

def filler_26(v):
    v = v * 26 + 1
    v = v * 26 + 2
    v = v * 26 + 3
    v = v * 26 + 4
    v = v * 26 + 5
    v = v * 26 + 6
    v = v * 26 + 7
    v = v * 26 + 8
    v = v * 26 + 9
    v = v * 26 + 10
    v = v * 26 + 11
    v = v * 26 + 12
    return v

def filler_27(v):
    v = v * 27 + 1
    v = v * 27 + 2
    v = v * 27 + 3
    v = v * 27 + 4
    v = v * 27 + 5
    v = v * 27 + 6
    v = v * 27 + 7
    v = v * 27 + 8
    v = v * 27 + 9
    v = v * 27 + 10
    v = v * 27 + 11
    v = v * 27 + 12
    return v

def filler_28(v):
    v = v * 28 + 1
    v = v * 28 + 2
    v = v * 28 + 3
    v = v * 28 + 4
    v = v * 28 + 5
    v = v * 28 + 6
    v = v * 28 + 7
    v = v * 28 + 8
    v = v * 28 + 9
    v = v * 28 + 10
    v = v * 28 + 11
    v = v * 28 + 12
    return v

def filler_29(v):
    v = v * 29 + 1
    v = v * 29 + 2
    v = v * 29 + 3
    v = v * 29 + 4
    v = v * 29 + 5
    v = v * 29 + 6
    v = v * 29 + 7
    v = v * 29 + 8
    v = v * 29 + 9
    v = v * 29 + 10
    v = v * 29 + 11
    v = v * 29 + 12
    return v

def filler_30(v):
    v = v * 30 + 1
    v = v * 30 + 2
    v = v * 30 + 3
    v = v * 30 + 4
    v = v * 30 + 5
    v = v * 30 + 6
    v = v * 30 + 7
    v = v * 30 + 8
    v = v * 30 + 9
    v = v * 30 + 10
    v = v * 30 + 11
    v = v * 30 + 12
    return v

def filler_31(v):
    v = v * 31 + 1
    v = v * 31 + 2
    v = v * 31 + 3
    v = v * 31 + 4
    v = v * 31 + 5
    v = v * 31 + 6
    v = v * 31 + 7
    v = v * 31 + 8
    v = v * 31 + 9
    v = v * 31 + 10
    v = v * 31 + 11
    v = v * 31 + 12
    return v

def filler_32(v):
    v = v * 32 + 1
    v = v * 32 + 2
    v = v * 32 + 3
    v = v * 32 + 4
    v = v * 32 + 5
    v = v * 32 + 6
    v = v * 32 + 7
    v = v * 32 + 8
    v = v * 32 + 9
    v = v * 32 + 10
    v = v * 32 + 11
    v = v * 32 + 12
    return v

def filler_33(v):
    v = v * 33 + 1
    v = v * 33 + 2
    v = v * 33 + 3
    v = v * 33 + 4
    v = v * 33 + 5
    v = v * 33 + 6
    v = v * 33 + 7
    v = v * 33 + 8
    v = v * 33 + 9
    v = v * 33 + 10
    v = v * 33 + 11
    v = v * 33 + 12
    return v

def filler_34(v):
    v = v * 34 + 1
    v = v * 34 + 2
    v = v * 34 + 3
    v = v * 34 + 4
    v = v * 34 + 5
    v = v * 34 + 6
    v = v * 34 + 7
    v = v * 34 + 8
    v = v * 34 + 9
    v = v * 34 + 10
    v = v * 34 + 11
    v = v * 34 + 12
    return v

def filler_35(v):
    v = v * 35 + 1
    v = v * 35 + 2
    v = v * 35 + 3
    v = v * 35 + 4
    v = v * 35 + 5
    v = v * 35 + 6
    v = v * 35 + 7
    v = v * 35 + 8
    v = v * 35 + 9
    v = v * 35 + 10
    v = v * 35 + 11
    v = v * 35 + 12
    return v

def filler_36(v):
    v = v * 36 + 1
    v = v * 36 + 2
    v = v * 36 + 3
    v = v * 36 + 4
    v = v * 36 + 5
    v = v * 36 + 6
    v = v * 36 + 7
    v = v * 36 + 8
    v = v * 36 + 9
    v = v * 36 + 10
    v = v * 36 + 11
    v = v * 36 + 12
    return v

def filler_37(v):
    v = v * 37 + 1
    v = v * 37 + 2
    v = v * 37 + 3
    v = v * 37 + 4
    v = v * 37 + 5
    v = v * 37 + 6
    v = v * 37 + 7
    v = v * 37 + 8
    v = v * 37 + 9
    v = v * 37 + 10
    v = v * 37 + 11
    v = v * 37 + 12
    return v

def filler_38(v):
    v = v * 38 + 1
    v = v * 38 + 2
    v = v * 38 + 3
    v = v * 38 + 4
    v = v * 38 + 5
    v = v * 38 + 6
    v = v * 38 + 7
    v = v * 38 + 8
    v = v * 38 + 9
    v = v * 38 + 10
    v = v * 38 + 11
    v = v * 38 + 12
    return v

def filler_39(v):
    v = v * 39 + 1
    v = v * 39 + 2
    v = v * 39 + 3
    v = v * 39 + 4
    v = v * 39 + 5
    v = v * 39 + 6
    v = v * 39 + 7
    v = v * 39 + 8
    v = v * 39 + 9
    v = v * 39 + 10
    v = v * 39 + 11
    v = v * 39 + 12
    return v

def filler_40(v):
    v = v * 40 + 1
    v = v * 40 + 2
    v = v * 40 + 3
    v = v * 40 + 4
    v = v * 40 + 5
    v = v * 40 + 6
    v = v * 40 + 7
    v = v * 40 + 8
    v = v * 40 + 9
    v = v * 40 + 10
    v = v * 40 + 11
    v = v * 40 + 12
    return v

