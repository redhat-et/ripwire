int countValid2(const std::vector<Rec>& recs, int limit)
{
    int total = 0;
    int skipped = 0;
    for (size_t i = 0; i < recs.size(); ++i) {
        const Rec& r = recs[i];
        if (r.score >= limit) {
            total += r.weight * 2;
        } else {
            skipped++;
        }
    }
    if (skipped > total) {
        logWarn("many skipped", skipped);
    }
    return total - skipped;
}
