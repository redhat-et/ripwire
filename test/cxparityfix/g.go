package p

func sw(x int) int {
	r := 0
	switch x {
	case 1:
		r = 10
	case 2:
		r = 20
	case 3:
		r = 30
	default:
		r = 0
	}
	return r
}

func bo(a, b, c bool) int {
	if a && b || c {
		return 1
	}
	return 0
}

func nl(xs, ys []int) int {
	n := 0
	for _, i := range xs {
		for _, j := range ys {
			if i == j {
				n += 1
			}
		}
	}
	return n
}
