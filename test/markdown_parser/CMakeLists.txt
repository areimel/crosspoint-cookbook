add_executable(MarkdownParserTest
  MarkdownParserTest.cpp
  ${REPO_ROOT}/lib/Markdown/MarkdownStreamParser.cpp
  ${REPO_ROOT}/lib/Markdown/md4c/md4c.c)

target_include_directories(MarkdownParserTest PRIVATE
  ${REPO_ROOT}/lib/Markdown
  ${REPO_ROOT}/lib/Markdown/md4c)

target_link_libraries(MarkdownParserTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main)

gtest_discover_tests(MarkdownParserTest)
