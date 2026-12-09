package fan

// Fanner has 60 implementors: a call through it is 61 edges, and the callees answer pages them like any other long list.
type Fanner interface {
	Fan() int
}

type T01 struct{}

func (t *T01) Fan() int { return 1 }

type T02 struct{}

func (t *T02) Fan() int { return 2 }

type T03 struct{}

func (t *T03) Fan() int { return 3 }

type T04 struct{}

func (t *T04) Fan() int { return 4 }

type T05 struct{}

func (t *T05) Fan() int { return 5 }

type T06 struct{}

func (t *T06) Fan() int { return 6 }

type T07 struct{}

func (t *T07) Fan() int { return 7 }

type T08 struct{}

func (t *T08) Fan() int { return 8 }

type T09 struct{}

func (t *T09) Fan() int { return 9 }

type T10 struct{}

func (t *T10) Fan() int { return 10 }

type T11 struct{}

func (t *T11) Fan() int { return 11 }

type T12 struct{}

func (t *T12) Fan() int { return 12 }

type T13 struct{}

func (t *T13) Fan() int { return 13 }

type T14 struct{}

func (t *T14) Fan() int { return 14 }

type T15 struct{}

func (t *T15) Fan() int { return 15 }

type T16 struct{}

func (t *T16) Fan() int { return 16 }

type T17 struct{}

func (t *T17) Fan() int { return 17 }

type T18 struct{}

func (t *T18) Fan() int { return 18 }

type T19 struct{}

func (t *T19) Fan() int { return 19 }

type T20 struct{}

func (t *T20) Fan() int { return 20 }

type T21 struct{}

func (t *T21) Fan() int { return 21 }

type T22 struct{}

func (t *T22) Fan() int { return 22 }

type T23 struct{}

func (t *T23) Fan() int { return 23 }

type T24 struct{}

func (t *T24) Fan() int { return 24 }

type T25 struct{}

func (t *T25) Fan() int { return 25 }

type T26 struct{}

func (t *T26) Fan() int { return 26 }

type T27 struct{}

func (t *T27) Fan() int { return 27 }

type T28 struct{}

func (t *T28) Fan() int { return 28 }

type T29 struct{}

func (t *T29) Fan() int { return 29 }

type T30 struct{}

func (t *T30) Fan() int { return 30 }

type T31 struct{}

func (t *T31) Fan() int { return 31 }

type T32 struct{}

func (t *T32) Fan() int { return 32 }

type T33 struct{}

func (t *T33) Fan() int { return 33 }

type T34 struct{}

func (t *T34) Fan() int { return 34 }

type T35 struct{}

func (t *T35) Fan() int { return 35 }

type T36 struct{}

func (t *T36) Fan() int { return 36 }

type T37 struct{}

func (t *T37) Fan() int { return 37 }

type T38 struct{}

func (t *T38) Fan() int { return 38 }

type T39 struct{}

func (t *T39) Fan() int { return 39 }

type T40 struct{}

func (t *T40) Fan() int { return 40 }

type T41 struct{}

func (t *T41) Fan() int { return 41 }

type T42 struct{}

func (t *T42) Fan() int { return 42 }

type T43 struct{}

func (t *T43) Fan() int { return 43 }

type T44 struct{}

func (t *T44) Fan() int { return 44 }

type T45 struct{}

func (t *T45) Fan() int { return 45 }

type T46 struct{}

func (t *T46) Fan() int { return 46 }

type T47 struct{}

func (t *T47) Fan() int { return 47 }

type T48 struct{}

func (t *T48) Fan() int { return 48 }

type T49 struct{}

func (t *T49) Fan() int { return 49 }

type T50 struct{}

func (t *T50) Fan() int { return 50 }

type T51 struct{}

func (t *T51) Fan() int { return 51 }

type T52 struct{}

func (t *T52) Fan() int { return 52 }

type T53 struct{}

func (t *T53) Fan() int { return 53 }

type T54 struct{}

func (t *T54) Fan() int { return 54 }

type T55 struct{}

func (t *T55) Fan() int { return 55 }

type T56 struct{}

func (t *T56) Fan() int { return 56 }

type T57 struct{}

func (t *T57) Fan() int { return 57 }

type T58 struct{}

func (t *T58) Fan() int { return 58 }

type T59 struct{}

func (t *T59) Fan() int { return 59 }

type T60 struct{}

func (t *T60) Fan() int { return 60 }

func UseFan(f Fanner) int {
	return f.Fan()
}
