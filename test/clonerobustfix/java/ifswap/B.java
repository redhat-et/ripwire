public class B {
    static int countValid(java.util.List<Rec> recs, int limit) {
        int total = 0;
        int skipped = 0;
        for (int i = 0; i < recs.size(); i++) {
            if (recs.get(i).score < limit) {
                skipped++;
            } else {
                total += recs.get(i).weight * 2;
            }
        }
        if (skipped > total) {
            log.warn("many skipped " + skipped);
        }
        return total - skipped;
    }
}
