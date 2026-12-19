const BadStruct = struct { error{foo} };

pub fn afterMissing() i32 {
    return 9;
}
