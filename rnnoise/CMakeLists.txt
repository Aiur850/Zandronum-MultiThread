add_library( rnnoise denoise.c rnn.c rnn_data.c rnn_reader.c pitch.c kiss_fft.c celt_lpc.c )
if(MSVC)
    # RNNoise requires IEEE handling of NaN and infinity.
    target_compile_options(rnnoise PRIVATE /fp:precise)
endif()
