public class B {
    static int countValid(java.util.List<Rec> recs, int limit) {
        int match = 0;
        int self = 0;
        for (int i = 0; i < recs.size(); i++) {
            if (recs.get(i).score >= limit) {
                match += recs.get(i).weight * 2;
            } else {
                self++;
            }
        }
        if (self > match) {
            log.warn("many skipped " + self);
        }
        return match - self;
    }
}
