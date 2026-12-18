// p28-cpp_containers のスターター（make validate で、テストが失敗することを確かめる）。何もしない Vec。
#ifndef LOWLAYER_VEC_HPP
#define LOWLAYER_VEC_HPP
#include <cstddef>
#include <stdexcept>
template <typename T>
class Vec {
 public:
  std::size_t size() const noexcept { return 0; }
  std::size_t capacity() const noexcept { return 0; }
  T& operator[](std::size_t) { throw std::logic_error("not implemented"); }
  T& at(std::size_t) { throw std::logic_error("not implemented"); }
  template <typename U> void push_back(U&&) {}
  template <typename... A> void emplace_back(A&&...) {}
  void pop_back() {}
  void reserve(std::size_t) {}
};
#endif
