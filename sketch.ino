void setup() {
  // put your setup code here, to run once:
  Serial.begin(115200);
  Serial.println("Hello, ESP32!");

  pinMode(13, INPUT);
  pinMode(12, OUTPUT);
}

void loop() {
 
 if(digitalRead(13)==HIGH){
    delay(1000); // this speeds up the simulation
    digitalWrite(12, HIGH);
    delay(1000); // this speeds up the simulation
    digitalWrite(12, LOW);
 }
}
