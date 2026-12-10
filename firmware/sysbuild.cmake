#
# Project-specific sysbuild extension (included automatically by sysbuild).
#
# After the Matter factory data has been generated, write the onboarding codes
# (manual pairing code, QR code payload, discriminator, passcode) to
# <build dir>/onboarding_codes.txt and copy the QR code image next to it.
#

set(factory_data_dir ${CMAKE_BINARY_DIR}/matter_factory_data/zephyr)
set(onboarding_txt ${CMAKE_BINARY_DIR}/onboarding_codes.txt)
set(onboarding_png ${CMAKE_BINARY_DIR}/onboarding_qrcode.png)
set(onboarding_script ${CMAKE_CURRENT_LIST_DIR}/scripts/onboarding_codes.py)

add_custom_command(
  OUTPUT ${onboarding_txt} ${onboarding_png}
  DEPENDS ${factory_data_dir}/factory_data.hex ${onboarding_script}
  COMMAND ${Python3_EXECUTABLE} ${onboarding_script} ${factory_data_dir} ${onboarding_txt}
  COMMAND ${CMAKE_COMMAND} -E copy ${factory_data_dir}/factory_data.png ${onboarding_png}
  COMMENT "Writing Matter onboarding codes"
)
add_custom_target(onboarding_codes ALL DEPENDS ${onboarding_txt} ${onboarding_png})
