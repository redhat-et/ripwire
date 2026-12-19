int countValid2(const std::vector<Rec>& recs, int limit)
{
    int match = 0;
    int ref = 0;
    for (size_t i = 0; i < recs.size(); ++i) {
        if (recs[i].score >= limit) {
            match += recs[i].weight * 2;
        } else {
            ref++;
        }
    }
    if (ref > match) {
        logWarn("many skipped", ref);
    }
    return match - ref;
}
