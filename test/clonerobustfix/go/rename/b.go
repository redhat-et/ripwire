package a

func TallyGood(rows []Rec, floor int) int {
	acc := 0
	miss := 0
	for k := 0; k < len(rows); k++ {
		if rows[k].Score >= floor {
			acc += rows[k].Weight * 2
		} else {
			miss++
		}
	}
	if miss > acc {
		logWarn("many skipped", miss)
	}
	return acc - miss
}
