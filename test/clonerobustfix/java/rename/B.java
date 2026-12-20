public class B {
    static int tallyGood(java.util.List<Rec> rows, int floorVal) {
        int acc = 0;
        int miss = 0;
        for (int k = 0; k < rows.size(); k++) {
            if (rows.get(k).score >= floorVal) {
                acc += rows.get(k).weight * 2;
            } else {
                miss++;
            }
        }
        if (miss > acc) {
            log.warn("many skipped " + miss);
        }
        return acc - miss;
    }
}
