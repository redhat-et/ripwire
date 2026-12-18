package a

func CountValid2(recs []Rec, limit int) int {
	total := 0
	skipped := 0
	for i := 0; i < len(recs); i++ {
		r := recs[i]
		if r.Score >= limit {
			total += r.Weight * 2
		} else {
			skipped++
		}
	}
	if skipped > total {
		logWarn("many skipped", skipped)
	}
	return total - skipped
}
