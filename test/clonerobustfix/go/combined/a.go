package a

func CountValid(recs []Rec, limit int) int {
	total := 0
	skipped := 0
	for i := 0; i < len(recs); i++ {
		if recs[i].Score >= limit {
			total += recs[i].Weight * 2
		} else {
			skipped++
		}
	}
	if skipped > total {
		logWarn("many skipped", skipped)
	}
	return total - skipped
}
