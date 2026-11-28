#include "core/NavigationHistory.h"

bool NavigationPlace::IsSameLine(const NavigationPlace &other) const {
  return account.GetId() == other.account.GetId() &&
         location.path == other.location.path &&
         location.line == other.location.line;
}

void NavigationHistory::Add(std::vector<NavigationPlace> *stack,
                            const NavigationPlace &place) {
  if (!stack->empty() && stack->back().IsSameLine(place)) {
    return;
  }
  stack->push_back(place);
  if (stack->size() > kMaxPlaces) {
    stack->erase(stack->begin());
  }
}

void NavigationHistory::Push(const NavigationPlace &place) {
  Add(&m_back, place);
  m_forward.clear();
}

std::optional<NavigationPlace>
NavigationHistory::Move(std::vector<NavigationPlace> *from,
                        std::vector<NavigationPlace> *to,
                        const NavigationPlace &current) {
  if (from->empty()) {
    return std::nullopt;
  }
  const NavigationPlace target = from->back();
  from->pop_back();
  Add(to, current);
  return target;
}

std::optional<NavigationPlace>
NavigationHistory::GoBack(const NavigationPlace &current) {
  return Move(&m_back, &m_forward, current);
}

std::optional<NavigationPlace>
NavigationHistory::GoForward(const NavigationPlace &current) {
  return Move(&m_forward, &m_back, current);
}
