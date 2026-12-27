// Synthetic compiler input only. No board, pull-up or pin timing qualified.
constexpr bringup::Board board = [] {
    bringup::Board pins{
        {lan925x::Device::Lan9254, lan925x::SpiPdi::Direct, 0x1234, 0,
         40'000'000, 40'000'000, true},
        12, 11, 13, 10};
    pins.waitAck = 9;
    pins.profile.higherDirectClock = true;
    pins.profile.directWait = lan925x::DirectWait::WaitAck;
    pins.profile.segments = S3Port::segments(lan925x::WaitPin::LowOpenDrain, 8);
    return pins;
}();
