public class B {
    static String joinNames(java.util.List<String> names, char sep) {
        StringBuilder out = new StringBuilder();
        for (String n : names) {
            if (out.length() > 0) {
                out.append(sep);
            }
            out.append(n);
        }
        return out.toString();
    }
}
