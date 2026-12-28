# Journal
**Total time Spent: 24 hours**

# Chose the MCU and did research on how to implement it
**Date: 20/12/2026**
**Time: 3 hours**

Before I started this project, I tried to find out if this was evern possible, I knew that people have gotten a Minecraft server to run on one microcontroller but has anyone been able ro run minecraft on 2, let alone two really, really powerful MCUs. After abour an hour of research, I found out that it is definetly possible to run a minecraft server on 2 MCU's while making sure that both MCUs are being used to their full capability.

Too make sure that the minecraft server could run atleast minecraft versions between 1.12 - 1.16+, I chose two of the most powerful microcontrollers to work together in Tandem, this is the STM32N657. I chose the STM32N657 as it has a dedicated Neochrome GPU, The 600 GOP Neural-ART accelerator and the gloriously powerful Cortex M55 Helium clocked at a powerful 800Mhz.

The Cortex M55 will be used for terrain and biome and Entity and Player physics. the Neochrome GPU will be used for lighting or be used to make and render minimap which can be broadcast over wifi as well separately from the server but I don't think I will do this. The MCU also includes hardware cryptography accelerators which I can also optionally use for Full Mojang online support as well as world seed and Loot RNG. The Neural accelerator will be used for Mob AI and pathfinding and can also be used to make a anticheat which runs on the server (or so gemini tells me).

Here's a random picture of the datasheet:

<img width="302" height="820" alt="image" src="https://github.com/user-attachments/assets/ed7155b8-bbfd-4bf6-be05-2920eba93d1d" />

# Designed the power, USB, Boot and Reset circuits
**Date: 20/12/2026**
**Time: 3 hours**

As the title suggests, I designed the power, USB, boot and reset circuits for the first MCU, This took me 3 hours to do, Now, Why did this take 3 hours to do?.
This took me 3 hours to do because the STM32 datasheet is very hard to understand and took me a few hours of back and forth with AI to get to understand it completely and how some pins require 3.3v while others require 1.8v and a few require 0.8-0.9v. It took me a while to sort that out and get it to work.

I also designed USB, Boot and reset circuits which took me an hour and were MUCH easier to understand and complete. Now that the basic power circuits are complete, I can move onto the interesting part where i design the ciruits which are actually required by the project.

Here are a few images to show what I designed:

<img width="627" height="278" alt="image" src="https://github.com/user-attachments/assets/032e0fa4-c82e-40a2-a4a4-5737f37f8542" />
<img width="472" height="205" alt="image" src="https://github.com/user-attachments/assets/f4038c5c-e201-4274-9304-e19eaa7e65ec" />

# Designed the rest of MCU A and MCU B
**Date: 21/12/2026**
**Time: 4 hours**

I finished designing all of MCU A, IS added Flash, PSRAM and the intermcu link which both MCU A and B will use to talk to each other
This took me an extra 3 hours to do because the datasheet for the PSRAM and NOR Flash is very annoying and difficult to read, if it was easy to read I might have been able to complete the task in like an hour, But the more you get exposed to these datasheets, the better you get at reading them (atleast I hope) so it should get easier to read them very soon.

I decided to use the MT25QU series of flash storage and the APS6040 for PSRAM chips. 

Here are a few images of the circuit:

<img width="462" height="237" alt="image" src="https://github.com/user-attachments/assets/64eb870b-6002-4ab0-abcd-5cf330e50338" />

And here is an image of the rest of MCU A

<img width="292" height="496" alt="image" src="https://github.com/user-attachments/assets/a3d959f7-fcc3-4484-a823-e0a7774bbb79" />

I then copy and pasted MCU A to make MCU B before changing a few of the net names to make sure that they won't fight, both MCUs will have separate PSRAM and Storage, Heres an image of MCU B

<img width="400" height="553" alt="image" src="https://github.com/user-attachments/assets/f6831814-ccaa-416c-84e7-6cc7458fcc8d" />

# Designed the rest of the circuit
**Date: 21/12/2026**
**Time: 4 hours**

I fully designed the circuit!

I can now move onto PCB routing!

Firstly, I added 2 USB ports with each port being connected to one STM32 chip however only one is connected to the buck converters and can supply power, here's a picture:

<img width="565" height="727" alt="image" src="https://github.com/user-attachments/assets/ec7bbbc4-5814-420a-b826-0ec3761af374" />

I added 2 Buck converters to convert +5V from USB to +3.3V and +1.8V, I decided to use 2 TPS62823DLC buck converters. Here's an picture:

<img width="472" height="462" alt="image" src="https://github.com/user-attachments/assets/40d5718d-6273-4582-8767-cbd4d08dbbd2" />

I also added an ESP32-C6-MINI-1 coprocesser which will handle all wifi and bluetooth for the board to help players access the server. Here's a picture:

<img width="562" height="418" alt="image" src="https://github.com/user-attachments/assets/2f9a1925-8313-4660-bed1-ccacbc4b8959" />

Lastly, I added 2 10-pin SWD headers for programming the ESP32. Here's a picture:

<img width="462" height="601" alt="image" src="https://github.com/user-attachments/assets/608bb9ed-ecd6-494d-a680-44e97a469bfe" />

Now, why did this take me 4 hours?
You see, the answer is very simple, Its always those damn datasheets, they are so confusing sometimes, especially those texas instruement ones.

# Started routing the board
**Date: 25/12/2026**
**Time: 4 hours**

First of all, Merry christmas and a happy new year to those who are reading this journal (late or not)

Today after spending 4 hours of continously routing, rerouting and trying to place caps between BGA balls, I successfully added all the decoupling capacitors to the 2 MCUs, from here my next steps are to complete the MCU link before going and completing the rest of the circuits, here is an image of the fully completed capacitor layout:

<img width="462" height="266" alt="image" src="https://github.com/user-attachments/assets/d932f73b-a186-4570-a5ed-daea0e9e5cfd" />

# Added USB, power and finished inter-MCU link
**Date: 27/12/2026**
**Time: 1.5 hours**

I completely added USB and power circuits to make sure that the whole board has power and can communicate through USB. There are two USB ports on this board, one for each MCU so they can be pogrammed individually, However only one of the USB ports can be used for data

Here is an image of the power circuit + MCU:

<img width="622" height="347" alt="image" src="https://github.com/user-attachments/assets/5d864415-9920-4242-876f-dc730f263413" />

After finishing the power cicuits I also went back and finished the MCU link, this was difficult as I hads to make sure that it is length tuned, they should all the about the same length
here is a picture of both MCUs with the link:

<img width="451" height="237" alt="image" src="https://github.com/user-attachments/assets/332851b1-c764-4863-b242-8e0915a83cd0" />

# Added Flash storage, PSRAM and the crystal oscillator
**Date: 27/12/2026**
**Time: 1.5 hours**

I added all the flash storage and PSRAM the chip requires to function, The added flash storage and PSRAM will allow the chip to hold and access more data at once allowing for better server performance. here is a picture of the crystal oscillator:

<img width="812" height="321" alt="image" src="https://github.com/user-attachments/assets/bff94b89-4dbf-4ad4-a4d1-ac4b18743795" />

I also added 2 crystal oscillators, one for each MCU, they will allow for precise timing

# finished the board and fixed all DRC errors
**Date: 28/12/2026**
**Time: 1 hours**

I fully finished the board by adding filled zones to clear out the remaining unconnected +3.3v, +1V8 and GND nets, I then ran DRC and got nearly a 100+ errors at first, However after taking 15 minutes to look the errors I was able to fix half of them, the remaining 30 minutes were used to fix the other half as they were much trickier and harder to fix

This board is now complete and ready to be fabricated, I only have to build firmware and add the BOM and other elements before submitting

here is a picture of the completed board:

<img width="983" height="678" alt="image" src="https://github.com/user-attachments/assets/c36529e0-22ea-46f7-be7c-12eeba70a09e" />

and the 3D model:

<img width="932" height="637" alt="image" src="https://github.com/user-attachments/assets/6754f970-3cd2-4cec-91be-cdfffb42bbf0" />

# Code
**Date: 28/12/2026**
**Time: 2 hour**

Using the firmware for bareiron (linked here [](https://github.com/p2r3/bareiron)), I was able to make firmware for the board. However, this firmware was originally designed to run on a single ESP32, Not 2 microcontrollers at once and definetly not 2 STM32s at once where the broadcasting is being handled by a ESP32. Which is why using some AI, I modified the code to allow me to run the server using both MCUswith both using the PSRAM and the QSPI flash memory.

I chose to use Bareiron as it would allow me to run minecraft 1.21.8 on the MCUs and already had a good framework for me to build off and make firmware more specifically suited for this

here is a picture of the bareiron repository which shows why I used it:

<img width="1090" height="531" alt="image" src="https://github.com/user-attachments/assets/35a407be-44e7-4118-9db7-2f83d3e9d1ed" />
