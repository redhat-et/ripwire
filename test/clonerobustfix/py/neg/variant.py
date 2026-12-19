def parse_header(stream, limit):
    fields = {}
    while True:
        line = stream.readline()
        if not line or line == "\r\n":
            break
        name, sep, value = line.partition(":")
        if sep and len(fields) < limit:
            fields[name.strip().lower()] = value.strip()
    return fields
