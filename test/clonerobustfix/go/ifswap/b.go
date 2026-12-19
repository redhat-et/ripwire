package a

func CountValid2(recs []Rec, limit int) int {
	total := 0
	skipped := 0
	for i := 0; i < len(recs); i++ {
		if recs[i].Score < limit {
			skipped++
		} else {
			total += recs[i].Weight * 2
		}
	}
	if skipped > total {
		logWarn("many skipped", skipped)
	}
	return total - skipped
}
