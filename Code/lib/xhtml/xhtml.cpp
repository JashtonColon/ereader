#include <fstream>
#include <iostream>
#include <sstream>
#include <string>


const std::string testBook = "the-spark-the-flame-and-the-blaze\\EPUB\\text\\ch001.xhtml";


bool isBookValid(const std::string& TestBook) {
    std::ifstream file(TestBook);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file.\n";
        return 1;
    }
    return 0;
}


int main(){
    std::ifstream file(testBook);
    isBookValid(testBook);

    std::ostringstream  buffer;
    buffer << file.rdbuf();
    std::string content = buffer.str();
    
}


