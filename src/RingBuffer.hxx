#ifndef RING_BUFFER_HXX
#define RING_BUFFER_HXX

#include <cassert>
#include <cstddef>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

namespace DataStructs {

using Index = std::size_t;
enum class WritePolicy {Reject, Overwrite};

/**
 * @brief A mutex based implementation of a fixed-size ring buffer (circular buffer) to be used in MPMC applications.
 * @tparam T The type of elements stored in the buffer.
 * @tparam Capacity The maximum number of elements that the buffer can hold.
 */
template <class T, std::size_t Capacity>
class RingBuffer {

  static_assert(std::is_nothrow_destructible_v<T>);
  static_assert(std::is_nothrow_move_constructible_v<T>);
  static_assert(Capacity > 0);
  static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

  public:
    /**
     * @brief Constructs a semantically empty ring buffer.
     * @post Memory space is allocated for `Capacity` number of elements but no objects are constructed.
     * @post `m_readIdx` = `m_writeIdx` = `m_elementCount` = 0.
     */
    RingBuffer() = default;

    /**
     * @brief The RingBuffer's destructor.
     * @pre `stop()` must have been called.
     * @post All existing elements are destructed.
     * @post The memory space of the byte buffer is deallocated.
     * @note The calling thread must ensure that the buffer is not in use by any other threads.
     */
    ~RingBuffer();

    RingBuffer(const RingBuffer&)            = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;
    RingBuffer(RingBuffer&&)                 = delete;
    RingBuffer& operator=(RingBuffer&&)      = delete;

  public:
    /**
     * @brief Clears the buffer and resets it to an empty state.
     * @post Any existing objects in the buffer are destroyed.
     * @post `m_elementCount` = `m_writeIdx` = `m_readIdx` = 0.
     * @post The allocated memory space of the buffer is preserved.
     * @note Thread safe operation.
     * @note Does not notify any threads waiting on `blocking_read`.
     */
    void clear();

    /**
     * @brief Reads the oldest element of the buffer.
     * @return A `std::optional<T>` containing the data read from the buffer, or `std::nullopt` if the buffer is empty.
     * @post This operation leaves the read element in a moved from state.
     * @note Thread safe operation.
     */
    [[nodiscard]] std::optional<T> read();

    /**
     * @brief Reads the oldest element from the buffer, if there is one available.
     *        Otherwise, it blocks the calling thread until there is an element available, or the buffer is stopped.
     * @return A `std::optional<T>` containing the data read from the buffer, or `std::nullopt` if the buffer was either empty or stopped.
     * @post This operation leaves the read element in a moved from state.
     * @note Thread safe operation.
     */
    [[nodiscard]] std::optional<T> blocking_read();

    /**
     * @brief Convenience function to query the maximum number of elements that the buffer can hold.
     */
    [[nodiscard]] constexpr std::size_t capacity() const noexcept {
      return Capacity;
    }

    /**
     * @brief Stops the buffer.
     * @post The `m_stop` flag is set to true.
     * @post All threads waiting on `blocking_read` are signaled to wake up.
     * @post No new writes are accepted.
     * @note If the buffer has remaining elements, those are drained.
     * @note Thread safe operation.
     */
    void stop();

    /**
     * @brief Attempts to write data to the buffer.
     * @param data The data to write to the buffer.
     * @param policy The policy that defines what happens when we write in a full buffer.
     *        `Reject` returns `false`, whereas `Overwrite` overwrites the oldest element
     *        in the buffer and advances both `m_readIdx` and `m_writeIdx` indeces.
     * @return `true` if the data was successfully written, `false` otherwise.
     * @note Thread safe operation.
     */
    template<class U>
    [[maybe_unused]] bool try_write(U&& data, WritePolicy policy = WritePolicy::Reject);

  private:
    /**
     * @brief Advances an index in a circular manner.
     * @note Wraps around to 0 if it reaches the buffer's capacity.
     * @param index The index to advance.
     */
    void advance_index(Index& index);

    /**
     * @brief Checks if the buffer is empty.
     * @return `true` if the buffer is empty, `false` otherwise.
     */
    [[nodiscard]] bool is_empty() const noexcept {return m_elementCount == 0;};

    /**
     * @brief Checks if the buffer is full.
     * @return `true` if the buffer is full, `false` otherwise.
     */
    [[nodiscard]] bool is_full()  const noexcept {return m_elementCount == Capacity;};

    /**
     * @brief Overwrites the oldest element in the buffer with new data.
     * @param data The data to overwrite the oldest element with.
     * @pre The mutex protecting the queue is locked.
     * @pre The buffer is full.
     * @pre The write policy is set to `overwrite`.
     * @post Both `m_readIdx` and `m_writeIdx` are incremented.
     * @post The buffer's FIFO order is preserved.
     */
    template<class U>
    void overwrite(U&& data);

    /**
     * @brief Writes new data into the next available memory slot.
     * @param data The data to write to the buffer.
     * @pre The mutex protecting the queue must be locked.
     * @pre Buffer is not full.
     * @post The input data is move constructed into the queue.
     * @post `m_ElementCount` and `m_writeIdx` are incremented by one.
     * @post A thread waiting on `blocking_read` is notified.
     */
    template<class U>
    void write(U&& data);

  private:
    alignas(T) std::byte m_storage[Capacity * sizeof(T)];
    Index m_readIdx {};
    Index m_writeIdx {};
    std::size_t m_elementCount {};
    std::condition_variable m_cv;
    std::mutex m_mtx;
    bool m_stop {false};
};

// ============================================================
// PUBLIC METHODS
// ============================================================

template <class T, std::size_t Capacity>
RingBuffer<T, Capacity>::~RingBuffer() {
  clear();
}

template <class T, std::size_t Capacity>
void RingBuffer<T, Capacity>::clear() {
  std::lock_guard<std::mutex> lock(m_mtx);
  while (m_elementCount !=0) {
    T* memSlot = reinterpret_cast<T*>(m_storage + m_readIdx * sizeof(T));
    std::destroy_at(memSlot);
    m_elementCount --;
    advance_index(m_readIdx);
  }
  assert(m_elementCount == 0);
  m_readIdx = m_writeIdx = 0;
}

template <class T, std::size_t Capacity>
std::optional<T> RingBuffer<T, Capacity>::read() {
  std::lock_guard<std::mutex> lock(m_mtx);
  if (is_empty()) {return std::nullopt;}
  T* memSlot = reinterpret_cast<T*>(m_storage + m_readIdx * sizeof(T));
  std::optional<T> data = std::move(*memSlot);
  std::destroy_at(memSlot);
  m_elementCount--;
  advance_index(m_readIdx);
  return data;
}

template <class T, std::size_t Capacity>
std::optional<T> RingBuffer<T, Capacity>::blocking_read() {
  std::unique_lock lock(m_mtx);
  m_cv.wait(lock, [this] {return (!is_empty() || m_stop);});
  if (m_stop && is_empty()) {return std::nullopt;}
  T* memSlot = reinterpret_cast<T*>(m_storage + m_readIdx * sizeof(T));
  std::optional<T> data = std::move(*memSlot);
  std::destroy_at(memSlot);
  m_elementCount--;
  advance_index(m_readIdx);
  return data;
}

template <class T, std::size_t Capacity>
void RingBuffer<T, Capacity>::stop() {
  {
    std::lock_guard lock(m_mtx);
    m_stop = true;
  }
  m_cv.notify_all();
}

template <class T, std::size_t Capacity>
template<class U>
bool RingBuffer<T, Capacity>::try_write(U&& data, WritePolicy policy) {
  std::lock_guard<std::mutex> lock(m_mtx);

  if (m_stop) {
    return false;
  }

  if (!is_full()) {
    write(std::forward<U>(data));
    return true;
  }

  // The buffer is full
  if (policy == WritePolicy::Overwrite) {
    overwrite(std::forward<U>(data));
    return true;
  }
  //else
  return false;
}

// ============================================================
// PRIVATE METHODS
// ============================================================

template <class T, std::size_t Capacity>
void RingBuffer<T, Capacity>::advance_index(Index& index) {
  index = (index + 1) % Capacity;
}

template<class T, std::size_t Capacity>
template<class U>
void RingBuffer<T, Capacity>::overwrite(U&& data) {

  T incomingData(std::forward<U>(data));

  T* memSlot = reinterpret_cast<T*>(
    m_storage + m_writeIdx * sizeof(T)
  );

  std::destroy_at(memSlot);
  std::construct_at(memSlot, std::move(incomingData));

  advance_index(m_readIdx);
  advance_index(m_writeIdx);
}

template<class T, std::size_t Capacity>
template<class U>
void RingBuffer<T, Capacity>::write(U&& data) {
  T* memSlot = reinterpret_cast<T*>(m_storage + m_writeIdx * sizeof(T));
  std::construct_at(memSlot, std::forward<U>(data));
  m_elementCount++;
  advance_index(m_writeIdx);
  m_cv.notify_one();
}

} // namespace DataStructs

#endif // RING_BUFFER_H
