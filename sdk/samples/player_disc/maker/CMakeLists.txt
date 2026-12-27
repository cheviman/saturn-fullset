# Name:         CMakeLists.txt
# Description:  The player_disc sample's disc maker (#1099): the program the player runs, built with the PC's compiler.
# Version:      0.1.0
# Created:      27-12-2026
# Author:       Sebastian Toyos

cmake_minimum_required(VERSION 3.21)
project(tower_maker LANGUAGES C)

find_package(Janus REQUIRED COMPONENTS disc)

disc_maker_add(tower_maker
	NAME "Tower Saturn"
	LIST ../player_files.txt
	SOURCES maker.c
	VERSION 1.0
)
