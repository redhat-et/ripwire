package a

func CountValid2(recs []Rec, limit int) int {
	match := 0
	self := 0
	for i := 0; i < len(recs); i++ {
		if recs[i].Score >= limit {
			match += recs[i].Weight * 2
		} else {
			self++
		}
	}
	if self > match {
		logWarn("many skipped", self)
	}
	return match - self
}
