public class B {
    static int countValid(java.util.List<Rec> recs, int limit) {
        int total = 0;
        int skipped = 0;
        for (int i = 0; i < recs.size(); i++) {
            Rec r = recs.get(i);
            if (r.score >= limit) {
                total += r.weight * 2;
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
