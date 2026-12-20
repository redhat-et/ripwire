std::string joinNames(const std::vector<std::string>& names, char sep)
{
    std::string out;
    out.reserve(names.size() * 8);
    for (const std::string& n : names) {
        if (!out.empty()) {
            out.push_back(sep);
        }
        out.append(n);
    }
    return out;
}
