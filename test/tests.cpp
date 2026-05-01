#include "RingBuffer.h"
#include <string>
#include <gtest/gtest.h>

namespace {

constexpr int DATA_1 = 42;
constexpr int DATA_2 = 69;
constexpr int DATA_3 = -1;
constexpr int DATA_4 = 2048;

// Tests concerning read returning nullopt.

TEST(RingBufferTest, Read_BufferIsEmpty_ReturnsNullopt) {
  DataStructs::RingBuffer<int, 4> buffer {};
  ASSERT_EQ(buffer.read(), std::nullopt);
}

TEST(RingBufferTest, ReadOne_BufferHasBeenCleared_ReadReturnsNullopt) {
  // Set-up
  DataStructs::RingBuffer<int, 4> buffer {};
  const auto success = buffer.try_write(42, DataStructs::WritePolicy::Reject);
  ASSERT_EQ(success, true);

  // Act
  buffer.clear();

  // Assert
  ASSERT_EQ(buffer.read(), std::nullopt);
}

TEST(RingBufferTest, WriteOneThenReadTwice_CapacityOfOne_SecondReadReturnsNullopt) {
  // Set-up
  DataStructs::RingBuffer<int, 2> buffer {};

  // Act
  buffer.try_write(100, DataStructs::WritePolicy::Overwrite);
  ASSERT_EQ(buffer.read(), 100);

  // Assert
  ASSERT_EQ(buffer.read(), std::nullopt);
}

TEST(RingBufferTest, WriteSomeThenRead_BufferInitiallyEmpty_ReadsCorrectly) {
  // Set-up
  DataStructs::RingBuffer<int, 4> buffer {};

  // Act
  buffer.try_write(DATA_1, DataStructs::WritePolicy::Overwrite);
  buffer.try_write(DATA_2, DataStructs::WritePolicy::Overwrite);
  buffer.try_write(DATA_3, DataStructs::WritePolicy::Overwrite);

  // Assert
  ASSERT_EQ(buffer.read(), DATA_1);
  ASSERT_EQ(buffer.read(), DATA_2);
  ASSERT_EQ(buffer.read(), DATA_3);
}

TEST(RingBufferTest, WriteSome_BufferHasReachedMaxCapacity_OverwritesThenReadsInCorrectOrder) {
  // Set-up
  DataStructs::RingBuffer<int, 2> buffer {};

  // Act
  buffer.try_write(DATA_1, DataStructs::WritePolicy::Overwrite);
  buffer.try_write(DATA_2, DataStructs::WritePolicy::Overwrite);
  buffer.try_write(DATA_3, DataStructs::WritePolicy::Overwrite);

  // Assert that FIFO order is preserved.
  ASSERT_EQ(buffer.read(), DATA_2);
  ASSERT_EQ(buffer.read(), DATA_3);
}

// Tests concerning the try_write function.

TEST(RingBufferTest, WriteOneMoreThanMaxCapacity_BufferHasReachedMaxCapacity_WriteFails) {
  // Set-up
  DataStructs::RingBuffer<int, 2> buffer {};

  // Act
  bool success = false;
  success = buffer.try_write(DATA_1, DataStructs::WritePolicy::Reject);
  ASSERT_EQ(success, true);

  success = buffer.try_write(DATA_2, DataStructs::WritePolicy::Reject);
  ASSERT_EQ(success, true);

  success = buffer.try_write(DATA_3, DataStructs::WritePolicy::Reject);
  ASSERT_EQ(success, false);

  // Assert
  ASSERT_EQ(buffer.read(), DATA_1);
  ASSERT_EQ(buffer.read(), DATA_2);
}

} // namespace

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
