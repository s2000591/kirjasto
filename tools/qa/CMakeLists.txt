# Include after the parent has configured JUCE 8.
juce_add_console_app(AudioProbe PRODUCT_NAME "AudioProbe")
target_sources(AudioProbe PRIVATE Probe.cpp)
target_compile_features(AudioProbe PRIVATE cxx_std_17)
target_compile_definitions(AudioProbe PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(AudioProbe PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
