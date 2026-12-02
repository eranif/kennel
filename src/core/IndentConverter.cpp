#include "core/IndentConverter.h"

IndentConverter::IndentConverter(int fromSize, const IndentStyle &to)
    : m_fromSize{fromSize}, m_to{to} {}

wxString IndentConverter::MakeIndent(int columns) const {
  const int newColumns = GetNewColumns(columns);
  if (!m_to.useTabs || m_to.size <= 0) {
    return wxString(' ', newColumns);
  }
  return wxString('\t', newColumns / m_to.size) +
         wxString(' ', newColumns % m_to.size);
}

int IndentConverter::GetNewColumns(int columns) const {
  if (m_fromSize <= 0 || m_to.size <= 0) {
    return columns;
  }
  const int levels = columns / m_fromSize;
  return levels * m_to.size + columns % m_fromSize;
}
