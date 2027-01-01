#include <gtest/gtest.h>

#include "RingBuffer.hxx"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <numeric>
#include <thread>
#include <vector>

using namespace DataStructs;

// ============================================================
// SINGLE-THREADED TESTS
// ============================================================

TEST(RingBufferSingleThreadTest, ReadFromBuffer_InitiallyEmpty_ReturnsNullopt) {
  // Set-up
  RingBuffer<int, 8> buffer;

  // Act
  EXPECT_EQ(buffer.capacity(), 8);

  // Assert
  EXPECT_FALSE(buffer.read().has_value());
}

TEST(RingBufferSingleThreadTest, ReadFromBuffer_ElementsPreviouslyWritten_ReadsSuccessfully) {
  // Set-up
  RingBuffer<int, 8> buffer;
  EXPECT_TRUE(buffer.try_write(10));
  EXPECT_TRUE(buffer.try_write(20));
  EXPECT_TRUE(buffer.try_write(30));

  // Act & Assert
  EXPECT_EQ(buffer.read(), 10);
  EXPECT_EQ(buffer.read(), 20);
  EXPECT_EQ(buffer.read(), 30);

  EXPECT_FALSE(buffer.read().has_value());
}

TEST(RingBufferSingleThreadTest, WriteToBuffer_BufferIsFull_RejectWrite) {
  // Set-up
  constexpr int N = 4;
  RingBuffer<int, N> buffer;
  for (int i = 0; i < N; ++i) {
    EXPECT_TRUE(buffer.try_write(i));
  }

  // Act & Assert
  EXPECT_FALSE(buffer.try_write(100));
  for (int i = 0; i < N; ++i) {
    EXPECT_EQ(buffer.read(), i);
  }
}

TEST(RingBufferSingleThreadTest, WriteToBuffer_PolicyIsOverwriteWhenFull_OverwriteOldestElement){
  // Set-up
  constexpr int N = 4;
  RingBuffer<int, N> buffer;

  // Act
  for (int i = 1; i <= N; ++i) {
    EXPECT_TRUE(buffer.try_write(i));
  }
  EXPECT_TRUE(buffer.try_write(5, WritePolicy::Overwrite));

  // Assert
  EXPECT_EQ(buffer.read(), 2);
  EXPECT_EQ(buffer.read(), 3);
  EXPECT_EQ(buffer.read(), 4);
  EXPECT_EQ(buffer.read(), 5);
  EXPECT_FALSE(buffer.read().has_value());
}

TEST(RingBufferSingleThreadTest, WriteToBuffer_MaxCapacityIsReached_WritesAreWrappedAroundCorrectly) {
  // Set-up
  constexpr int N = 4;
  RingBuffer<int, N> buffer;

  // Act
  for (int i = 1; i <= N; ++i) {
    EXPECT_TRUE(buffer.try_write(i));
  }
  EXPECT_EQ(buffer.read(), 1);
  EXPECT_EQ(buffer.read(), 2);
  EXPECT_TRUE(buffer.try_write(5));
  EXPECT_TRUE(buffer.try_write(6));

  // Assert
  EXPECT_EQ(buffer.read(), 3);
  EXPECT_EQ(buffer.read(), 4);
  EXPECT_EQ(buffer.read(), 5);
  EXPECT_EQ(buffer.read(), 6);
  EXPECT_FALSE(buffer.read().has_value());
}

TEST(RingBufferSingleThreadTest, WriteToBuffer_BufferWasWrittenThenCleared_TheElementAfterTheClearIsWritten) {
  // Set-up
  RingBuffer<int, 8> buffer;

  // Act
  buffer.try_write(10);
  buffer.try_write(20);
  buffer.try_write(30);
  buffer.clear();
  EXPECT_FALSE(buffer.read().has_value());

  // Assert
  EXPECT_TRUE(buffer.try_write(100));
  EXPECT_EQ(buffer.read(), 100);
}

TEST(RingBufferSingleThreadTest, WriteToBuffer_BufferWasStopped_WriteIsRejected) {
  // Set-up
  RingBuffer<int, 8> buffer;

  // Act
  EXPECT_TRUE(buffer.try_write(10));
  buffer.stop();
  EXPECT_FALSE(buffer.try_write(20));
  EXPECT_EQ(buffer.read(), 10); // Existing elements must still be readable.

  // Assert
  EXPECT_FALSE(buffer.read().has_value()); // Once drained, no more elements are available.
}

// ============================================================
// MULTITHREADED TESTS
// ============================================================

TEST(RingBufferMultiThreadTest, SingleProducerSingleConsumer) {
  // Set-up
  constexpr int ELEMENTS = 10000;
  RingBuffer<int, 64> buffer;
  std::vector<int> received;
  received.reserve(ELEMENTS);

  // Act
  std::thread producer([&]() {
    for (int i = 0; i < ELEMENTS; ++i) {
      while (!buffer.try_write(i)) {
        std::this_thread::yield();
      }
    }
    buffer.stop();
  });

  std::thread consumer([&]() {
    while (auto value = buffer.blocking_read()) {
      received.push_back(*value);
    }
  });

  producer.join();
  consumer.join();

  // Assert
  ASSERT_EQ(received.size(), ELEMENTS);

  for (int i = 0; i < ELEMENTS; ++i) {
    EXPECT_EQ(received[i], i);
  }
}

TEST(RingBufferMultiThreadTest, MultipleProducersMultipleConsumers) {
  // Set-up
  constexpr int PRODUCERS = 4;
  constexpr int CONSUMERS = 4;
  constexpr int ELEMENTS_PER_PRODUCER = 5000;
  constexpr int TOTAL_ELEMENTS = PRODUCERS * ELEMENTS_PER_PRODUCER;
  RingBuffer<int, 64> buffer;
  std::vector<int> received;
  received.reserve(TOTAL_ELEMENTS);
  std::mutex receivedMutex;
  std::vector<std::thread> producers;
  std::vector<std::thread> consumers;

  // Act
  for (int i = 0; i < CONSUMERS; ++i) { // Start consumers.
    consumers.emplace_back([&]() {
      while (auto value = buffer.blocking_read()) {
        std::lock_guard<std::mutex> lock(receivedMutex);
        received.push_back(*value);
      }
    });
  }

  for (int producer = 0; producer < PRODUCERS; ++producer) { // Start producers.
    producers.emplace_back([&, producer]() {
      const int start = producer * ELEMENTS_PER_PRODUCER;
      const int end = start + ELEMENTS_PER_PRODUCER;

      for (int value = start; value < end; ++value) {
        while (!buffer.try_write(value)) {
          std::this_thread::yield();
        }
      }
    });
  }

  for (auto& producer : producers) { // Wait until all producers finish.
    producer.join();
  }

  // Stop wakes up consumers once the remaining elements have been drained.
  buffer.stop();

  for (auto& consumer : consumers) {
    consumer.join();
  }

  // Assert
  ASSERT_EQ(received.size(), TOTAL_ELEMENTS);
  std::sort(received.begin(), received.end()); // Every produced element must have been received exactly once.
  for (int i = 0; i < TOTAL_ELEMENTS; ++i) {
    EXPECT_EQ(received[i], i);
  }
}

TEST(RingBufferMultiThreadTest, MultipleConsumers_BufferIsStopped_AllConsumersWakeUp) {
  // Set-up
  constexpr int CONSUMERS = 4;
  RingBuffer<int, 8> buffer;
  std::atomic<int> completed{0};
  std::vector<std::thread> consumers;

  // Act
  for (int i = 0; i < CONSUMERS; ++i) {
    consumers.emplace_back([&]() {
      auto result = buffer.blocking_read();
      EXPECT_FALSE(result.has_value());
      completed.fetch_add(1);
    });
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(50)); // Give consumers an opportunity to enter blocking_read.
  buffer.stop();
  for (auto& consumer : consumers) {
    consumer.join();
  }

  // Assert
  EXPECT_EQ(completed.load(), CONSUMERS);
}
