int countValid2(const std::vector<Rec>& recs, int limit)
{
    int skipped = 0;
    int total = 0;
    for (size_t i = 0; i < recs.size(); ++i) {
        if (recs[i].score >= limit) {
            total += recs[i].weight * 2;
        } else {
            skipped++;
        }
    }
    if (skipped > total) {
        logWarn("many skipped", skipped);
    }
    return total - skipped;
}
