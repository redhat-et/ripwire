public class B {
    static int countValid(java.util.List<Rec> recs, int limit) {
        int skipped = 0;
        int total = 0;
        for (int i = 0; i < recs.size(); i++) {
            if (recs.get(i).score >= limit) {
                total += recs.get(i).weight * 2;
            } else {
                skipped++;
            }
        }
        if (skipped > total) {
            log.warn("many skipped " + skipped);
        }
        return total - skipped;
    }
}
