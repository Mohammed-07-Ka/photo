file(READ "CMakeLists.txt" _content)
string(REPLACE "add_custom_target(dist" "add_custom_target(aom_dist" _updated "${_content}")
file(WRITE "CMakeLists.txt" "${_updated}")
