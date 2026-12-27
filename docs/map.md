# The map of the original

`original/batty.tap` is the 48K Spectrum game, 30142 bytes. This page says where each thing is and how the game behaves. `tools/map/map.json` has every item with its offset, address and format, and `tools/map/check.py` decodes them all to `build/map/`. Addresses are those of the running original. Numbers with `0x` are hexadecimal.

## The tape

| Offset | Length | What |
|---|---|---|
| 0 | 21 | header of the BASIC program |
| 21 | 45 | the program: 41 bytes, which are machine code after a short `USR` line |
| 66 | 6916 | the loading screen, no header. Its data starts at 69 |
| 6982 | 23160 | the game, no header. Its data starts at 6985 |

The code in the program moves itself to 0x67D7, loads 6912 bytes to 0x4000 and 23156 bytes to 0x6800, and runs on into 0x6800. Nothing is packed or scrambled, so address A of the game is at offset 6985 + A - 0x6800.

The start-up at 0x6800 makes a table of shifted bytes at 0xF200. It puts moved copies of the ball and of three bats in empty places (table at 0x68D7: picture, a bit for each shift, place). Then it turns the pictures into a form that its plotter needs: each second byte is XORed with the byte before it, for each entry of the frame table. A picture is in that table an odd number of times.

## Pictures

A sprite has 2 bytes, its width in bytes and its height, then for each 8 pixels a mask byte and a picture byte, top row first. A set mask bit is a pixel of the sprite, white when the picture bit is set, else black. A pixel with mask 0 is transparent.

`0x777E + 2 x type` has the address of the frame list of a type of thing. A list has a word for each frame, the address of a sprite.

| Type | Thing | Frames |
|---|---|---|
| 1 | bat | 0 normal, 1 the same moved by 4; 2 and 3 the left and right parts while it grows; 4 wide, 5 moved; 6 to 10 it becomes a gun, 11 the gun moved; 12 to 15 the way back; 16 to 19 |
| 2 | ball | 0 to 7 moved by 0 to 7 pixels; 8 the ball that smashes |
| 3 | things of the screen | life, 1UP, 2UP, HI, digits, post, magnet that pulls, magnet at rest |
| 4 | prize | 0 to 9 the kinds below; 10 a bomb |
| 5 | shot | 0 and 1 in flight, 2 to 5 it ends |
| 6 | jets | 0 and 1 in turn, 2 as 0 |
| 7 | spark | 0 to 4 |
| 8 | flying saucer | 0 to 9 |
| 9 | bird | 0 to 13 |
| 10 | burst | 0 to 9 |
| 11 | the label 400 | 0 |

The pair of jets is 27 rows high. A prize shows 12 of them, without the flames: the game writes the height in the picture.

Other pictures have one bit for each pixel. The border pieces, the backgrounds and the pictures of the menu have the bottom row first. The letters are 49 pictures of 8 x 6 at 0x6A15, in the order 0 to 9, A to Z, then signs; 0x26 is a space. The digits of the scores are 8 bytes of mask and 8 of picture in turn, 16 for each digit from 0x6975.

A block is 16 x 8. There are 7 shapes of 16 bytes at 0xAEFF. Shape 0 is the block. The table at 0xAF6F gives the order of the light that runs over a new block: shapes 1, 5, 2, 6, 3, 4, 4, 0. The Spectrum's colour of block colour c is at 0xAEEB + c.

## The screen

256 x 192. The border has pipes 8 pixels wide at the left, right and top. The play area is x 8 to 247, y 8 to 191. The background is 16 x 16, one of four by the level's low two bits (table at 0x8EE0). Blocks stand in 15 columns and 12 rows from x 8, y 32.

A cell of 8 x 8 is in shadow in the first column and the first row of the play area, and when the cell up and left of it is part of a block. The first column is in shadow over blocks too.

Panel: 1UP at 28, 12; 2UP at 204, 12; HI at 120, 12. The scores are at y 21, x 16, 192 and 104. Lives less one are at y 185, x 8 and each 16 pixels. In double play a post stands at 125, 169. The drawing order is panel, magnets, blocks, then the things in the order of their table.

## Levels

15 levels of 180 bytes, row by row. Their addresses are at 0x6CBD. A byte is 0xC0 for no block. Else bits 0 to 3 are the colour, and bit 5 says that the block never breaks. When a round starts, a block of colour 1 to 5 gets bit 4: it breaks at the next hit. Colours 6 to 9 have no bit 4 and need two hits. During play bit 7 says that the block is gone.

After round 15 the levels start again, and the round goes on counting.

Magnets: a list for each level, address at 0x8E06. A list has its count, then x and y for each. The magnet's picture is at x, y, and what it feels is 15 x 14 at x + 5, y + 5. At the start of a round a random bit decides whether a magnet pulls (frame 6) or rests (frame 7).

## Time

The loop at 0xBA83 is a pass. Every rate below is for each pass. The game waits for the 50 Hz interrupt when none came during its sounds and one of these is true, where n is the number of things in view:

- n is less than 4.
- n is 4, and the bat is of normal width with a prize falling, or there are 3 balls and shots.
- n is more than 4, and the load is less than 35. The load is 5, and for each thing a number from 0x98F8 + 2 x type, the second one when its x is not a multiple of 8.

Then a pass takes one frame. If not, it takes as long as its work: about 0.06 frames, 0.04 for each ball, 0.07 for each thing, 0.0008 for each byte of its picture, the sounds, then 0.02 and 0.07 for each thing. With three balls or in double play the game becomes up to 1.5 times slower. `src/rules/pace.c` has this rule.

Between rounds: the round's number shows for 60 frames, then the light runs over the blocks that take more than one hit in 8 steps of 2 frames. After a lost bat 45 frames pass, after a finished round 30. The end of a game shows for 180.

The menu changes to the high scores after 301 frames, and back after 533.

## A pass

1. When the high random byte is 0x99, one magnet changes between pull and rest, with a sound.
2. Read the keys. Add 1 to the clock.
3. A new alien, perhaps. Take a random number.
4. Move the bat. In double play, move the second bat with its own keys, then keep each in its half: the first ends at x 128, the second starts there.
5. Move each of the 11 things, by its type.
6. The light on hit blocks goes on.
7. If a bat has the jets, the round ends that way.
8. If no ball or no block is left, the bat is lost or the round is finished.
9. Things with y of 192 or more go.
10. Sounds.
11. Keys 1 to 4 pause.

### Things

11 records of 22 bytes at 0x9AD0: three balls, two shots, the second bat, the first bat, the second half of a growing bat, the prize or bomb, the alien, the jets. `thing_t` in `src/rules/rules.h` names the bytes. Bit 7 of the type means that this is the last pass of the thing.

Movement: an angle of 0 to 63, 0 right, 16 down, 32 left, 48 up, and a speed. The steps in 1/256 pixel are speed x table 0xAD58, for the cosine and the sine. To mirror an angle: ((angle XOR m) + 1) AND 63, with m 0x3F at the top or a block's top or bottom, and 0x1F at a side.

Two things meet when their boxes touch, sizes w and h. For a bat or a shot with an alien, and the first bat with a prize, the boxes are 2 smaller.

### Random numbers

State: two bytes, low and high, and an address that starts at 0x8000. Each step reads the byte v at the address: low = low + keys + v + 5, high = high + (NOT v) + 0x16 + the low byte of the address. Then the address goes up by 1, and from 0x9FFF back to 0x8000. The start is low 0x17, high 0x8E, and keys 6.

The bytes at 0x8000 to 0x9FFF are the original's own code, pictures and variables, so a few of them change in play. The new game reads them as they are on the tape.

### The bat

4 pixels a pass, left and right, between x 8 and 248 less its width. Width 28, wide 44. It is at y 173.

- **It grows** (prize 0): 2 pixels each second pass, as two halves that move apart. It gets smaller in the same way at the next prize of another kind.
- **It becomes a gun** (prize 1) in five frames, and goes back when the bat gets another prize. During that time each pass makes a click.
- **The gun:** fire makes a shot when one of two is free and the delay of 22 or 23, less 2 a pass, is over. A shot starts at x + 12, y 172, and goes up 6 a pass.

### The ball

Starts on the bat with speed 3 and angle 8, held for 192 passes or until fire. In double play it starts on one bat and then on the other, round by round.

- Every 4 passes a counter goes up. At 127 the angle's low four bits go up by 4 (0 becomes 4). A bat, a block that breaks or an alien sets the counter to 0.
- Every 8 passes a second counter goes up. At 0x94 the speed goes up by 1, to 6 at most.
- Under y 152 and when its last y was less than 170, it can meet a bat. Where it hits, x + 3 less the bat's x, picks one of the zones at 0xABEE (normal) or 0xABFC (wide). A zone gives a row of 6 angles at 0xAC0A, for the old angles 4, 8, 12, 20, 24, 28. Bit 2 of the zone means: mirror left and right before and after.
- A bat that catches (prize 3, normal width) holds the ball for 176 passes or until fire. The place on the bat gives the angle: place + 0x24, but 0x34 for 0x30.
- **Magnet:** when the ball's box touches a magnet that pulls, the angle turns by 1 each pass, up or down by the side where it came in. When the ball leaves, or the magnet rests, the angle becomes the nearest multiple of 4 that is not straight, and the magnet has no effect for 2 passes.
- An alien that it touches bursts, and the ball gets a random direction.

### Blocks

A thing looks for a block when its y is less than 128 and y + h is 32 or more. The row is the first that its box touches, then the column of its x. If there is no block, it tries the column to the right when the box reaches it, then the row below when the box goes 8 or more into it, then right of that.

The block pushes the thing out on a side that has no block, and that the thing can have come from by its angle. With two such sides it is the one where the thing is less deep. Then the angle turns.

- A block that never breaks, or needs one more hit, shines: 5 can shine at once, 15 passes each.
- Points of a block by its row: 120, 110, 100, 90, down to 10 for the last. Twice that for colours 6 and up.
- With the smash ball (prize 7) every block but the solid ones breaks at once, and the ball goes on straight. It lasts until 248 even passes have gone by, counted for each ball.
- A block that breaks gives a prize when the low four bits of the high random byte are less than 5 and no prize or bomb is there. In double play the middle column gives none.

### Prizes

The kind comes from a table of 16 by the high random byte, taken again when it would do nothing now: the kind that the bat has, slow with a slow ball, three balls with more than one, a second extra life with the same bat, jets twice, a gun for both bats. From round 7 on it is another table, and the jets come only at one in four of their chances.

A prize falls with 8/256 pixel more each pass, to 2 pixels. A bat can take it at y 160 to 175. It gives 400 points, and the label 400 jumps up and to one side.

| Kind | Effect |
|---|---|
| 0 | wide bat |
| 1 | gun |
| 2 | three balls |
| 3 | the bat catches the ball |
| 4 | speed 2 for all balls, for a time |
| 5 | a life |
| 6 | jets: the bat flies away, and each block that is left gives its points |
| 7 | smash |
| 8 | 5000 points |
| 9 | the alien bursts, and no other comes while the bat has this |

A bomb that hits a bat takes the bat.

### Aliens

One at a time, when 43 blocks or fewer are left, not in level 5 and not with prize 9. A bird in odd rounds, a saucer in even ones, from x 64 or 168. It comes in 1 pixel a pass to y 8, then flies with speed 1. Each 4 passes its angle goes 1 nearer to an angle that it wants, and there it wants a random one. A block turns it: it goes to the place beside the block 1 pixel a pass. It drops a bomb when the two random bytes add to a multiple of 64 and there is no prize.

350 points for an alien, by ball, shot, bat or prize 9.

### Lives and scores

3 lives. One more when the score reaches 30000, 60000, 100000, 150000, 200000, 250000, 500000 and 750000 (table at 0x9654). In double play the players share the lives, and each has the score of what falls or breaks in their half.

A lost bat is 10 sparks that fly from it with speed 2.

The ten high scores have the text form of their lines, from 0x900E. A player with more than the last one gives five letters: left and right change one, from 0 to 0x27 and round, fire goes on. The new game keeps them until it ends, as the original does.

## Controls

| Menu | Left | Right | Fire |
|---|---|---|---|
| keyboard | A D G J L | S F H K ENTER | CAPS SHIFT row, Q row, P row, SPACE row |
| Kempston | stick | stick | button |
| cursor | 5 | 8 | 0 |
| Interface II | 6 | 7 | 0 |

In double play with the keyboard for both: A and D, S and F, and the two left rows for player 1; J and L, K and ENTER, and the two right rows for player 2.

Menu keys: 1, 2 and 3 choose the kind of game, A and B the controls of the players, 0 starts.

## Sound

The speaker only. Five sounds can play. Each pass plays a short piece of each, one after the other, with the times below. A tone of half h has 13 x h + 14 T-states on and 13 x h + 64 off.

| Number | When | Each pass |
|---|---|---|
| 1 | a block breaks | 8 cycles of 0x44, once |
| 2 | a block shines | 24 of 0x30, once |
| 3 | the ball hits a bat or a wall | 4 of 0x66, once |
| 4 | the ball leaves the bat | noise 9, 0x14, once |
| 5 | the bat flies away | 1 cycle, longer by 3 each time |
| 6 | an alien bursts | 1 cycle of a random length, longer by 8 each time to 0xA0, and once more from 0x21 |
| 7 | a life | 3 cycles in every second pass, shorter each time |
| 8 | the bat is lost | 2 cycles, the second 8 shorter |
| 9 | the bat grows | 1 cycle, shorter by 11 each time |
| 10 | the bat gets smaller | 1 cycle, longer by 11 each time |
| 11 | a shot | noise 4, 0x0F, once |
| 12 | a prize | 10 cycles, each 8 shorter, once |

Four places are for all sounds, and a new one takes the first that is free, or else the fifth place. Sound 2 is always in the fifth place and sound 6 in the fourth. While sound 2 plays, the pass does not wait for the interrupt.

## Faults of the original

The new game has them too, but for the last.

- The last row of the bird `alien/bird3` is the head of the next picture, `alien/bird4`. That bird therefore has 17 rows, not 18.
- In some levels a magnet stands over the high score.
- A ball that meets a bat with an angle that is not a multiple of 4 stops the original. No play reaches this. The new game leaves the angle as it is.

## What no code uses

The items `unused/`: two routines, two pieces of routines, and some bytes between tables. The text in `text/hidden` shows only when the byte at 0xB973 is 0, and it is 1.
