#include <Wire.h>
#include <LiquidCrystal_I2C.h>

//Taking care of all components required for Experiment setup 1
const uint8_t  BTN_PIN   = 12; //push button to be used for typing
const uint8_t  SPACE_PIN = 11; //push button to be used as space/moving 1 char to the right
const uint8_t  NEW_PIN   = 10; //push button used for starting new game or triggering hint (cause who knows morse code)
const uint8_t  TIMEBAR_LED_PINS[4] = {2, 3, 4, 5}; //4 LEDs are used as an indicator of the remaining time
const uint8_t  RED_PIN = 7, GREEN_PIN = 6, BLUE_PIN = 8; //RGB led is used for indicating success throughout the whole game
const uint8_t  POT_PIN = A2; //potentiometer is used for adjusting the time limit for each round
const uint8_t  BUZZER_PIN = 9; //buzzer



//buzzer begin
//note frequencies
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_G4  392
#define NOTE_A4  440
#define NOTE_B4  494
#define NOTE_C5  523
#define NOTE_E5  659
#define NOTE_G5  784
#define NOTE_C6  1047
#define NOTE_DS3 156
#define NOTE_G3  196
#define REST     0

int winMelody[] = {NOTE_C5, NOTE_E5, NOTE_G5, NOTE_C6, REST, NOTE_G5, NOTE_C6};
int winDurations[] = {150, 150, 150, 400, 100, 150, 600}; //ms

int loseMelody[] = {NOTE_G4, NOTE_F4, NOTE_E4, NOTE_D4, NOTE_C4};
int loseDurations[] = {300, 300, 300, 300, 800};

void playSong(int melody[], int durations[], int length) {
  for (int i = 0; i < length; i++) {
    if (melody[i] == REST) {
      noTone(BUZZER_PIN);
    } else {
      tone(BUZZER_PIN, melody[i], durations[i]);
    }
    delay(durations[i] * 1.2); //small gap
    noTone(BUZZER_PIN);
  }
}

void playWin() {
  playSong(winMelody, winDurations, sizeof(winMelody) / sizeof(winMelody[0]));
}

void playLose() {
  playSong(loseMelody, loseDurations, sizeof(loseMelody) / sizeof(loseMelody[0]));
}
//buzzer end

//important game constants - I could maybe try to make the game impossible muhahaha
const int DASH_MS = 250;
const int DEBOUNCE_MS = 20; //i decided to tackle debouncing as when playing the buttons will be pressed lots of the time rasantly and there is mainly no delay delay that would filter it naturally
const int LETTER_GAP_MS = 700; //if nothing happens we assume the typing of the letter is done
const int  MAX_SYMBOLS = 4; //4 is the most chars needed to interpret a letter

const int  TARGET_LEN = 20; //how long sequnce will be generated
const int  MIN_SPACES = 2; //I decided to also introduce some spaces, so it looks better
const int  MAX_SPACES = 4;

const int MIN_TIME_S = 30; //lower bound limit to be adjusted by the potentiometer
const int MAX_TIME_S = 240;

LiquidCrystal_I2C lcd(0x27, 20, 4);

//dictionary
const char* const MORSE[26] = {
  ".-",   "-...", "-.-.", "-..",  ".",    "..-.", "--.",  "....", "..",
  ".---", "-.-",  ".-..", "--",   "-.",   "---",  ".--.", "--.-", ".-.",
  "...",  "-",    "..-",  "...-", ".--",  "-..-", "-.--", "--.."
};

//game vars
bool	   playing = false; //self explenatory
bool     hintOn = false; //self explenatory
char     target[TARGET_LEN + 1]; //array of generated chars
int  pos = 0; //self explenatory
int  correct = 0; //self explenatory
int gameStart = 0; //self explenatory
int timeLimit = 0; //self explenatory

int lastSecs = 0;
int shownLimit = 0;

//stats
int rounds = 0; //self explenatory
int totalRate = 0; //self explenatory

//morse input
char     symbols[MAX_SYMBOLS + 1]; //what we type is put there
int  symCount = 0;

bool     stableState = false; //key button actually pressed (basically the state after debouncing)

//inputs
bool spaceLast = false;
bool newLast = false;
int spaceChange = 0;
int newChange = 0;
bool lastRaw = false;
int lastRawChange = 0;
int pressStart = 0;
int lastRelease = 0;


//to save myself time with the RGB led
void setRGB(int r, int g, int b) {
  analogWrite(RED_PIN, r);
  analogWrite(GREEN_PIN, g);
  analogWrite(BLUE_PIN, b);
}

//determine LED's color based on the score
void showSuccessColor() {
  if (!rounds) {
    setRGB(0, 0, 0);
    return;
  }
  
  int avg = totalRate/rounds;
  
  if (avg < 50) {
    setRGB(255, 0, 0);
  } else if (avg < 80) {
    setRGB(255, 100, 0);      
  } else {
    setRGB(0, 255, 0);
  }
}


//control of the timebar
void showTimeLeds(int timeLeft, bool allOff = false) {
  if (allOff) {
    for (int i = 0; i < 4; i++) {
      digitalWrite(TIMEBAR_LED_PINS[i], LOW);
    }
    return;
  }

  int lit = ceil((float)timeLeft * 4 / timeLimit);
  for (int i = 0; i < 4; i++) {
    digitalWrite(TIMEBAR_LED_PINS[i], i < lit);
  }
}

//determinig the time limit for rounds
int readLimitSeconds() {
  return map(analogRead(POT_PIN), 0, 1023, MIN_TIME_S, MAX_TIME_S);
}

//filtering presses (debouncing)
bool buttonPressed(uint8_t pin, bool &lastState, int &lastChange) {
  bool rawValue = digitalRead(pin);
  if (rawValue != lastState && (millis() - lastChange) >= DEBOUNCE_MS) {
    lastChange = millis();
    lastState = rawValue;
    return rawValue;
  }
  return false;
}

//I wouldn;t consider this cheating haha
void showHint() {
  lcd.setCursor(0, 3);
  lcd.print("                    ");
  
  if (!hintOn || pos >= TARGET_LEN) {
    return;
  }
  
  lcd.setCursor(0, 3);
  if (target[pos] == ' ') {
    lcd.print("Next: SPACE");
  } else {
    lcd.print("Next: ");
    lcd.print(target[pos]);
    lcd.print("  ");
    lcd.print(MORSE[target[pos] - 'A']);
  }
}


//print the generated symbols
void showSymbols() {
  lcd.setCursor(12, 2);
  lcd.print("        ");
  lcd.setCursor(12, 2);
  lcd.print(symbols);
}


void generateTarget() {
  for (int i = 0; i < TARGET_LEN; i++) {
    target[i] = 'A' + random(26);
  }
  target[TARGET_LEN] = '\0'; //ridici znak na konec

  uint8_t spaces = random(MIN_SPACES, MAX_SPACES+1);
  uint8_t placed = 0;
  
  while (placed < spaces) {
    int pozice = random(1, TARGET_LEN - 1); //never as first or last char
    //and not two spaces in a row
    if (target[pozice - 1] != ' ' && target[pozice] != ' ' && target[pozice + 1] != ' ') {
      target[pozice] = ' ';
      placed++;
    }
  }
}


//the fun starts
void startGame() {
  randomSeed(micros()); //at je to random
  generateTarget();
  
  timeLimit = readLimitSeconds() * 1000; //conversion to ms

  //udelame reset
  pos = 0;
  correct = 0;
  symCount = 0;
  symbols[0] = '\0';
  lastSecs = 0xFFFF;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(target);
  showHint();

  gameStart = millis(); //when was the game satrted
  playing = true;
}

//what ahppens if game ended
void endGame(bool timeUp) {
  playing = false;
  showTimeLeds(0, true);

  int roundRate = (correct * 100) / TARGET_LEN;   //vypocet skore
  totalRate += roundRate;
  rounds++;
  showSuccessColor();

  lcd.clear();
  lcd.setCursor(0, 0);
  if (timeUp) {
    lcd.print("YOU LOSER!");
    playLose();
  } else {
    lcd.print("I AM SURPRISED");
    playWin();
  }
  
  lcd.setCursor(0, 1);
  lcd.print("Correct: ");
  lcd.print(correct);
  lcd.print("/");
  lcd.print(TARGET_LEN);
  
  lcd.setCursor(0, 2);
  lcd.print("Round: ");
  lcd.print(roundRate);
  lcd.print("%  Avg: ");
  lcd.print(totalRate / rounds);
  lcd.print("%");
  
  shownLimit = 0;
}

void enteredChar(char c) {
  if (c == target[pos]) {
    correct++;
  }
  
  lcd.setCursor(pos, 1);
  lcd.print(c);
  pos++;
  showHint();
  
  if (pos >= TARGET_LEN) {
    endGame(false);
  }
}

int8_t decodeSymbols() {
  symbols[symCount] = '\0';
  for (int i = 0; i < 26; i++) {
    if (strcmp(symbols, MORSE[i]) == 0){
      return i;
    }
  }
  return -1;
}

void finishLetter() {
  int idx = decodeSymbols();
  
  symCount = 0;
  symbols[0] = '\0';
  showSymbols();
  if (idx >= 0) enteredChar('A' + idx);
}


void setup() {
	//Serial.begin(115200);

	pinMode(BTN_PIN, INPUT);
	pinMode(SPACE_PIN, INPUT);
	pinMode(NEW_PIN, INPUT);
	for (int i = 0; i < 4; i++) {
		pinMode(TIMEBAR_LED_PINS[i], OUTPUT);
	}
	pinMode(RED_PIN, OUTPUT);
	pinMode(GREEN_PIN, OUTPUT);
	pinMode(BLUE_PIN, OUTPUT);
	
	setRGB(0, 0, 0);
	showTimeLeds(0, true);


	lcd.init();
	lcd.backlight();
	
	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print("MORSE CODE GAME");
	lcd.setCursor(0, 1);
	lcd.print("START = right button");
	shownLimit = 0;
}

void loop() {
	uint32_t now = millis();

	//shall we start or help me not suffer????
	if (buttonPressed(NEW_PIN, newLast, newChange)) {
		if (playing) {
		  hintOn = !hintOn;
		  showHint();
		} else {
		  startGame();
		}
	}

	//space or we skip char
	if (buttonPressed(SPACE_PIN, spaceLast, spaceChange) && playing) {
		if (symCount > 0) {
			finishLetter();
		}

		if (playing) {
			enteredChar(' ');
		}
	}

  
	//morse key debounce - not using the buttonPressed function as here I need to determine the lenght of the press. Maybe improve the function in the future?
	bool rawInut = digitalRead(BTN_PIN);
	if (rawInut != lastRaw) {
		lastRaw = rawInut;
		lastRawChange = now;
	}
	
	if ((now - lastRawChange) >= DEBOUNCE_MS && rawInut != stableState) {
		stableState = rawInut;

		if (stableState) {
			pressStart = now;
		} else if (playing) {
		  uint32_t duration = now - pressStart;
		  if (symCount < MAX_SYMBOLS) {
  			symbols[symCount++] = (duration >= DASH_MS) ? '-' : '.';
  			symbols[symCount] = '\0';
  			showSymbols();
		  }
		  lastRelease = now;
		}
  }

  //letter finished after a pause
  if (playing && !stableState && symCount > 0 && (now - lastRelease) >= LETTER_GAP_MS) {
    finishLetter();
  }

  //timer
  if (playing) {
    uint32_t elapsed = millis() - gameStart;
    if (elapsed >= timeLimit) {
      endGame(true);
    } else {
      uint32_t remaining = timeLimit - elapsed;
      showTimeLeds(remaining);
      uint16_t secs = remaining / 1000;
      if (secs != lastSecs) {
        lastSecs = secs;
        lcd.setCursor(0, 2);
        lcd.print("Time:");
        lcd.print(secs);
        lcd.print("s  ");
      }
    }
  }

  //while waiting, show the time limit set with the potentiometer
  if (!playing) {
    uint16_t s = readLimitSeconds();
    if (s != shownLimit) {
      shownLimit = s;
      lcd.setCursor(0, 3);
      lcd.print("New game, limit:");
      lcd.print(s);
      lcd.print("s");
      if (s < 100) lcd.print(" ");
    }
  }
}
