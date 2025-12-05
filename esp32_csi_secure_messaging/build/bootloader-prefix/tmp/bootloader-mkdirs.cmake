# Distributed under the OSI-approved BSD 3-Clause License.  See accompanying
# file Copyright.txt or https://cmake.org/licensing for details.

cmake_minimum_required(VERSION 3.5)

file(MAKE_DIRECTORY
  "/home/ilya/esp/esp-idf/components/bootloader/subproject"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/tmp"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/src/bootloader-stamp"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/src"
  "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/src/bootloader-stamp"
)

set(configSubDirs )
foreach(subDir IN LISTS configSubDirs)
    file(MAKE_DIRECTORY "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/src/bootloader-stamp/${subDir}")
endforeach()
if(cfgdir)
  file(MAKE_DIRECTORY "/home/ilya/MIPT/Protect_information/Project/esp32_csi_secure_messaging/build/bootloader-prefix/src/bootloader-stamp${cfgdir}") # cfgdir has leading slash
endif()
