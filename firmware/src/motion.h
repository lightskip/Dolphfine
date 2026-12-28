// The motion sensor (BMI270). It only tells us how the Cardputer is held.
#pragma once
bool motionBegin();                          // after keysBegin, same wires. false = no sensor, then the water just lies flat
bool motionRead(float& x, float& y, float& z);   // in g, 1 = the earth pulls
