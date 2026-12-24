# Writes to OUTPUT a C++ source that defines OpenCLClangSourceHash, the SHA-256
# hash of the contents of the files listed in INPUTS, one path per line.
file(STRINGS "${INPUTS}" Files)
set(Hashes "")
foreach(File IN LISTS Files)
  file(SHA256 "${File}" Hash)
  string(APPEND Hashes "${Hash}")
endforeach()
string(SHA256 SourceHash "${Hashes}")
file(CONFIGURE OUTPUT "${OUTPUT}"
  CONTENT "extern const char OpenCLClangSourceHash[] = \"@SourceHash@\";\n"
  @ONLY)
