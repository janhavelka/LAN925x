// Synthetic 8-bit dual-latch configuration. Compile only.
constexpr bringup::ParallelBoard board{
    {{1,2,4,5,6,7,8,9,-1,-1,-1,-1,-1,-1,-1,-1}, 10,11,12,13,14},
    {lan925x::Device::Lan9253, 0x8A, 0, 8, lan925x::ParallelAddressing::DualLatch},
    0x1234, {0x5678, 0, 1}};
