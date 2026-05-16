cmake_minimum_required(VERSION 3.20)
project(ClientZIVPO LANGUAGES CXX)

# Build both the service and the GUI app
add_subdirectory(gui_app)
add_subdirectory(service)
