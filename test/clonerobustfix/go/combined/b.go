package a

func TallyGood(rows []Rec, floor int) int {
	miss := 0
	acc := 0
	for k := 0; k < len(rows); k++ {
		row := rows[k]
		if row.Score < floor {
			miss++
		} else {
			acc += row.Weight * 2
		}
	}
	if miss > acc { logWarn("many skipped", miss) }
	return acc - miss
}
