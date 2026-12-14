/* type_version.c:24:NF */ extern Value MkSemVer (Zone *z, i32 major, i32 minor, i32 patch, Str preRelease, Str build);
/* type_version.c:57:NF */ extern Error vVersionInnerFormat (Value in, Writer w);
/* type_version.c:75:NF */ extern u128 vVersionHash (Value in, u128 chain);
/* type_version.c:81:NF */ extern Error vVersionFormat (Value in, struct Format fmt, Writer w);
/* type_version.c:87:NF */ extern Error vVersionToJSON (Value in, Writer w);
/* type_version.c:93:NF */ extern Error vVersionPretty (Value in, RichBlock b);
/* type_version.c:153:NF */ extern i8 vVersionCompare (Value a, Value b);
/* type_version.c:178:NF */ extern Value vVersionIndex (Value in, Value key);
/* type_version.c:204:NF */ extern Value vVersionIndexSet (Zone *z, Value ver, Value key, Value value);
