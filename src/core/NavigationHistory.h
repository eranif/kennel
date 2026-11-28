#pragma once

#include "core/Account.h"
#include "core/FileLocation.h"

#include <optional>
#include <vector>

// A place in a file that the user was at: the file (an account, and a path in
// the notation of that account) and the line and column in it (see
// FileLocation, from 1).
struct NavigationPlace {
  Account account;
  FileLocation location;

  // The same file and the same line (the column does not count).
  bool IsSameLine(const NavigationPlace &other) const;
};

// Where the user was before a jump (a Find Definition), and where the user came
// back from: two stacks, as a browser has. One list for all the files; a place
// stays in it after its file was closed. GUI-free.
class NavigationHistory {
public:
  // The user is about to jump: `place` is where the user is now. It can be
  // gone back to, and what could be gone forward to is forgotten. A place that
  // is on the top already is not added twice.
  void Push(const NavigationPlace &place);

  // Back: the place before the jump, or nothing. `current` is where the user is
  // now; it can be gone forward to.
  std::optional<NavigationPlace> GoBack(const NavigationPlace &current);
  // Forward: the place that the user came back from, or nothing. `current` is
  // where the user is now; it can be gone back to.
  std::optional<NavigationPlace> GoForward(const NavigationPlace &current);

  bool CanGoBack() const { return !m_back.empty(); }
  bool CanGoForward() const { return !m_forward.empty(); }

private:
  // Takes the top of `from` and puts `current` on `to`.
  std::optional<NavigationPlace> Move(std::vector<NavigationPlace> *from,
                                      std::vector<NavigationPlace> *to,
                                      const NavigationPlace &current);
  // Puts `place` on `stack`, unless it is on the top already; the oldest
  // places go when there are more than kMaxPlaces.
  void Add(std::vector<NavigationPlace> *stack, const NavigationPlace &place);

  static constexpr size_t kMaxPlaces = 100;
  std::vector<NavigationPlace> m_back;
  std::vector<NavigationPlace> m_forward;
};
