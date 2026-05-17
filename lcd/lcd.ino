#include <SPI.h>
#include <MFRC522.h>
#include <Servo.h>
#include <Keypad.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>  // Biblioteca do LCD I2C

#define RST_PIN 9
#define SS_PIN  10
MFRC522 mfrc522(SS_PIN, RST_PIN);

#define Buzzer    5
#define ServoPin 6

Servo servo;

// LCD I2C 16x2 no endereço 0x27
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Estados de configuração
enum ConfigState { NORMAL,
                   REG_MASTER1, REG_MASTER2, REG_NEW,
                   DEL_MASTER1, DEL_MASTER2, DEL_CONFIRM };
ConfigState configState = NORMAL;

const String MasterTag = "DF C5 D0 C3"; // MasterTag do Kauê Sanchez
const int MAX_TAGS = 10;
String allowedTags[MAX_TAGS];
int tagCount = 1;
String UIDCard = "";

// Teclado matricial
enum { ROWS=4, COLS=4 };
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {A0, A1, A2, A3};
byte colPins[COLS] = {3, 2, 7, 8};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

String password = "1234", inputPassword = "";
int tentativas = 0;
bool bloqueado = false;
unsigned long lastAttemptTime = 0;
const unsigned long lockTime = 30000;

// Controle de troca de senha
bool alterandoSenha = false;
int etapaSenha = 0;
String novaSenha = "";

// Função para imprimir no Serial e no LCD
void printBoth(const String &line1, const String &line2 = "") {
  Serial.println(line1);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0,16)); // mostra até 16 caracteres na linha 1
  lcd.setCursor(0, 1);
  if (line2.length() > 0) {
    lcd.print(line2.substring(0,16)); // mostra até 16 caracteres na linha 2
  }
}

void setup() {
  Serial.begin(9600);
  SPI.begin(); 
  mfrc522.PCD_Init();
  servo.attach(ServoPin); 
  servo.write(10);
  pinMode(Buzzer, OUTPUT);

  lcd.init();
  lcd.backlight();

  allowedTags[0] = "0D D8 F5 03"; // Exemplo de cartão autorizado
  printBoth("sistema iniciado");
}

void loop() {
  if (bloqueado) {
    if (millis() - lastAttemptTime >= lockTime) desbloquear();
    else modoBloqueado();
    return;
  }
  resetSistema();

  if (configState != NORMAL) {
    if (lerUID()) {
      printBoth("config=" + String(configState), "UID=" + UIDCard);

      if (configState == REG_MASTER1 && UIDCard == MasterTag) {
        configState = REG_MASTER2;
        printBoth("[CONFIG]", "Confirme MasterTag");
      } else if (configState == REG_MASTER2 && UIDCard == MasterTag) {
        configState = REG_NEW;
        printBoth("Cadastre novo cartão");
      } else if (configState == REG_NEW && UIDCard != MasterTag) {
        if (tagCount < MAX_TAGS) {
          allowedTags[tagCount++] = UIDCard;
          printBoth("Cartao cadastrado");
          confirmarSom();
        } else {
          printBoth("[ERROR]", "Limite atingido");
          erroSom();
        }
        configState = NORMAL;
      } else if (configState == DEL_MASTER1 && UIDCard == MasterTag) {
        configState = DEL_MASTER2;
        printBoth("[CONFIG]", "Confirme MasterTag");
      } else if (configState == DEL_MASTER2 && UIDCard == MasterTag) {
        configState = DEL_CONFIRM;
        printBoth("[CONFIG]", "Aproxime p/ deletar");
      } else if (configState == DEL_CONFIRM && UIDCard != MasterTag) {
        bool found = false;
        for (int i = 0; i < tagCount; i++) {
          if (allowedTags[i] == UIDCard) {
            found = true;
            for (int j = i; j < tagCount - 1; j++) allowedTags[j] = allowedTags[j + 1];
            tagCount--;
            printBoth("Cartao removido");
            confirmarSom();
            break;
          }
        }
        if (!found) {
          printBoth("[WARN]", "Cartao n/ existe");
          erroSom();
        }
        configState = NORMAL;
      }
    }
    char cfgKey = keypad.getKey(); 
    if (cfgKey) printBoth("[TAG]", String(cfgKey));
    return;
  }

  if (lerUID()) {
    printBoth("[INFO]", "UID lido: " + UIDCard);
    if (UIDCard == MasterTag || isAllowed(UIDCard)) acessoPermitido();
    else tentativaFalha();
  }

  char key = keypad.getKey(); 
  if (!key) return;
  printBoth("[TAG]", "Tecla: " + String(key));
  if (key == 'C') {
    configState = REG_MASTER1;
    printBoth("Solicita Cadastro");
  } else if (key == 'D') {
    configState = DEL_MASTER1;
    printBoth("Solicita Delecao");
  } else if (key == 'B') {
    printBoth("Trocando Senha");
    alterandoSenha = true;
    etapaSenha = 1;
    inputPassword = "";
  } else processarTeclado(key);
}

void resetSistema() {
  noTone(Buzzer);
  servo.write(10);
}

void processarTeclado(char key) {
  if (alterandoSenha) {
    if (key == '#') {
      if (etapaSenha == 1) {
        if (inputPassword == password) {
          printBoth("Nova Senha?");
          etapaSenha = 2;
          inputPassword = "";
        } else {
          printBoth("Senha Incorreta");
          erroSom();
          alterandoSenha = false;
          etapaSenha = 0;
          inputPassword = "";
        }
      } else if (etapaSenha == 2) {
        novaSenha = inputPassword;
        password = novaSenha;
        printBoth("Senha Alterada");
        confirmarSom();
        alterandoSenha = false;
        etapaSenha = 0;
        inputPassword = "";
      }
    } else if (key == '*') {
      inputPassword = "";
      printBoth("Entrada Apagada");
    } else {
      inputPassword += key;
      printBoth("Digitado: " + inputPassword);
    }
    return;
  }

  if (key == '#') {
    if (inputPassword == password) acessoPermitido();
    else tentativaFalha();
    inputPassword = "";
  } else if (key == '*') {
    inputPassword = "";
    printBoth("Senha limpa");
  } else {
    inputPassword += key;
    printBoth( "inputPassword: " + inputPassword);
  }
}

void acessoPermitido() {
  printBoth("Acesso permitido");
  servo.write(180);
  for (int i = 0; i < 2; i++) { 
    tone(Buzzer, 800); 
    delay(200); 
    noTone(Buzzer); 
    delay(200); 
  } 
  delay(3000);
  servo.write(10); 
  tentativas = 0;
}

void tentativaFalha() {
  printBoth("Acesso negado");
  tentativas++;
  if (tentativas >= 3) {
    bloqueado = true; 
    lastAttemptTime = millis();
    printBoth("SISTEMA BLOQUEADO!");
  } else {
    tone(Buzzer, 3000); 
    delay(1000); 
    noTone(Buzzer);
  }
}

void modoBloqueado() {
  tone(Buzzer, 2000 + (millis() % 1000));
  if (lerUID() && UIDCard == MasterTag) desbloquear();
  char key = keypad.getKey(); 
  if (key) {
    printBoth("[KEY] (Bloq.)", String(key));
    if (key == '#' && inputPassword == password) desbloquear();
    else if (key == '#') printBoth("[WARN]", "Senha incorreta");
    inputPassword = "";
  }
}

void desbloquear() {
  printBoth( "Sistema desbloqueado");
  bloqueado = false; 
  tentativas = 0; 
  configState = NORMAL; 
  resetSistema();
}

bool lerUID() {
  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) return false;
  UIDCard = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    if (mfrc522.uid.uidByte[i] < 0x10) UIDCard += "0";
    UIDCard += String(mfrc522.uid.uidByte[i], HEX);
    if (i < mfrc522.uid.size - 1) UIDCard += " ";
  }
  UIDCard.toUpperCase();
  mfrc522.PICC_HaltA();
  return true;
}

bool isAllowed(const String &uid) {
  for (int i = 0; i < tagCount; i++) if (allowedTags[i] == uid) return true;
  return false;
}

// Sons de confirmação e erro
void confirmarSom() {
  for (int i = 0; i < 2; i++) {
    tone(Buzzer, 1000); delay(150); noTone(Buzzer); delay(100);
  }
}

void erroSom() {
  tone(Buzzer, 300); delay(1000); noTone(Buzzer);
}
