#ifndef KHICAS_HELP_EXAMPLES_H
#define KHICAS_HELP_EXAMPLES_H

#include <stddef.h>

inline bool help_example_space(char character) {
  return character == ' ' || character == '\t' || character == '\r' || character == '\n';
}

// The table uses top-level semicolons between examples. Keep semicolons in
// program bodies, nested expressions and double-quoted strings in the example.
inline size_t next_help_example(const char *& remaining, const char *& begin) {
  if (!remaining)
    return 0;
  while (help_example_space(*remaining) || *remaining == ';')
    ++remaining;
  begin = remaining;
  unsigned depth = 0;
  bool in_string = false;
  for (; *remaining; ++remaining) {
    const char character = *remaining;
    if (in_string && character == '\\' && remaining[1]) {
      ++remaining;
    } else if (character == '"') {
      in_string = !in_string;
    } else if (!in_string) {
      if (character == ';' && !depth)
        break;
      if (character == '(' || character == '[' || character == '{')
        ++depth;
      if (depth && (character == ')' || character == ']' || character == '}'))
        --depth;
    }
  }
  const char *end = remaining;
  if (*remaining == ';') {
    ++remaining;
    if (*remaining == '\\')
      ++remaining;
  }
  while (end > begin && help_example_space(end[-1]))
    --end;
  return end - begin;
}

#endif
