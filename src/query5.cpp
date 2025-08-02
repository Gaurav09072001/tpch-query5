#include "query5.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <thread>
#include <mutex>
#include <algorithm>
#include <iomanip>
#include <stdexcept>
#include <chrono>
#include <cstdlib>

namespace {
    // Industry-standard constants and configurations
    constexpr char DELIMITER = '|';
    constexpr int DEFAULT_THREADS = 1;
    constexpr size_t MIN_CHUNK_SIZE = 1000;
    constexpr size_t INITIAL_TABLE_CAPACITY = 10000000;
    
    // Performance-optimized string trimming
    std::string trim(const std::string& str) {
        const auto start = str.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) {
            return std::string();
        }
        const auto end = str.find_last_not_of(" \t\r\n");
        return str.substr(start, end - start + 1);
    }
    
    // Safe numeric parsing with error handling
    int parseInteger(const std::string& str) {
        try {
            return std::stoi(str);
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse integer: " + str);
        }
    }
    
    double parseDouble(const std::string& str) {
        try {
            return std::stod(str);
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to parse double: " + str);
        }
    }
    
    // Efficient CSV line parsing
    std::vector<std::string> splitLine(const std::string& line) {
        std::vector<std::string> result;
        std::stringstream ss(line);
        std::string field;
        
        while (std::getline(ss, field, DELIMITER)) {
            result.emplace_back(trim(field));
        }
        return result;
    }
}

// Enhanced command line argument parsing with validation
bool parseArgs(int argc, char* argv[], std::string& r_name, std::string& start_date, 
               std::string& end_date, int& num_threads, std::string& table_path, 
               std::string& result_path) {
    
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg(argv[i]);
            
            if (arg == "--r_name" && i + 1 < argc) {
                r_name = argv[++i];
            } else if (arg == "--start_date" && i + 1 < argc) {
                start_date = argv[++i];
            } else if (arg == "--end_date" && i + 1 < argc) {
                end_date = argv[++i];
            } else if (arg == "--threads" && i + 1 < argc) {
                num_threads = parseInteger(argv[++i]);
                if (num_threads <= 0) {
                    throw std::invalid_argument("Number of threads must be positive");
                }
            } else if (arg == "--table_path" && i + 1 < argc) {
                table_path = argv[++i];
            } else if (arg == "--result_path" && i + 1 < argc) {
                result_path = argv[++i];
            } else if (arg == "--help") {
                std::cout << "TPC-H Query 5 - Industrial Implementation\n\n";
                std::cout << "Usage: " << argv[0] << " [options]\n\n";
                std::cout << "Options:\n";
                std::cout << "  --r_name <region>     Region name (default: ASIA)\n";
                std::cout << "  --start_date <date>   Start date YYYY-MM-DD (default: 1994-01-01)\n";
                std::cout << "  --end_date <date>     End date YYYY-MM-DD (default: 1995-01-01)\n";
                std::cout << "  --threads <num>       Number of threads (default: 1)\n";
                std::cout << "  --table_path <path>   Path to TPC-H .tbl files (default: ./data)\n";
                std::cout << "  --result_path <path>  Output file path (default: ./output/results.txt)\n";
                std::cout << "  --help                Show this help\n\n";
                std::cout << "Example:\n";
                std::cout << "  " << argv[0] << " -r ASIA -t 4 -d /data/tpch -o results.txt\n";
                return false;
            } else {
                std::cerr << "Warning: Unknown argument: " << arg << std::endl;
            }
        }
        
        // Input validation
        if (start_date >= end_date) {
            throw std::invalid_argument("Start date must be before end date");
        }
        
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Argument parsing error: " << e.what() << std::endl;
        return false;
    }
}

// Optimized table loading with proper error handling and memory management
bool loadTableFromFile(const std::string& file_path, 
                      const std::vector<std::string>& column_names,
                      std::vector<std::map<std::string, std::string>>& table_data) {
    
    std::ifstream file(file_path);
    if (!file.is_open()) {
        std::cerr << "Error: Cannot open file " << file_path << std::endl;
        return false;
    }
    
    table_data.clear();
    table_data.reserve(INITIAL_TABLE_CAPACITY);
    
    std::string line;
    size_t line_number = 0;
    size_t successful_rows = 0;
    
    while (std::getline(file, line)) {
        ++line_number;
        
        if (line.empty()) continue;
        
        // Remove trailing delimiter if present
        if (!line.empty() && line.back() == DELIMITER) {
            line.pop_back();
        }
        
        auto fields = splitLine(line);
        
        if (fields.size() != column_names.size()) {
            std::cerr << "Warning: Line " << line_number << " in " << file_path 
                      << " has " << fields.size() << " fields, expected " << column_names.size() << std::endl;
            continue;
        }
        
        std::map<std::string, std::string> row;
        for (size_t i = 0; i < column_names.size(); ++i) {
            row[column_names[i]] = std::move(fields[i]);
        }
        
        table_data.emplace_back(std::move(row));
        ++successful_rows;
    }
    
    table_data.shrink_to_fit(); // Optimize memory usage
    std::cout << "Loaded " << successful_rows << " rows from " << file_path << std::endl;
    return true;
}

// Function to read TPCH data with comprehensive error handling
bool readTPCHData(const std::string& table_path, 
                  std::vector<std::map<std::string, std::string>>& customer_data,
                  std::vector<std::map<std::string, std::string>>& orders_data,
                  std::vector<std::map<std::string, std::string>>& lineitem_data,
                  std::vector<std::map<std::string, std::string>>& supplier_data,
                  std::vector<std::map<std::string, std::string>>& nation_data,
                  std::vector<std::map<std::string, std::string>>& region_data) {
    
    std::cout << "Loading TPC-H data from: " << table_path << std::endl;
    
    try {
        // TPC-H schema definitions
        const std::vector<std::string> customer_cols = {
            "c_custkey", "c_name", "c_address", "c_nationkey", "c_phone", "c_acctbal", "c_mktsegment", "c_comment"
        };
        const std::vector<std::string> orders_cols = {
            "o_orderkey", "o_custkey", "o_orderstatus", "o_totalprice", "o_orderdate", 
            "o_orderpriority", "o_clerk", "o_shippriority", "o_comment"
        };
        const std::vector<std::string> lineitem_cols = {
            "l_orderkey", "l_partkey", "l_suppkey", "l_linenumber", "l_quantity", "l_extendedprice", 
            "l_discount", "l_tax", "l_returnflag", "l_linestatus", "l_shipdate", "l_commitdate", 
            "l_receiptdate", "l_shipinstruct", "l_shipmode", "l_comment"
        };
        const std::vector<std::string> supplier_cols = {
            "s_suppkey", "s_name", "s_address", "s_nationkey", "s_phone", "s_acctbal", "s_comment"
        };
        const std::vector<std::string> nation_cols = {
            "n_nationkey", "n_name", "n_regionkey", "n_comment"
        };
        const std::vector<std::string> region_cols = {
            "r_regionkey", "r_name", "r_comment"
        };
        
        // Load all tables
        bool success = true;
        success &= loadTableFromFile(table_path + "/customer.tbl", customer_cols, customer_data);
        success &= loadTableFromFile(table_path + "/orders.tbl", orders_cols, orders_data);
        success &= loadTableFromFile(table_path + "/lineitem.tbl", lineitem_cols, lineitem_data);
        success &= loadTableFromFile(table_path + "/supplier.tbl", supplier_cols, supplier_data);
        success &= loadTableFromFile(table_path + "/nation.tbl", nation_cols, nation_data);
        success &= loadTableFromFile(table_path + "/region.tbl", region_cols, region_data);
        
        if (success) {
            std::cout << "Successfully loaded all TPC-H tables\n";
            std::cout << "Data Summary:\n";
            std::cout << "  Customers: " << customer_data.size() << "\n";
            std::cout << "  Orders: " << orders_data.size() << "\n";
            std::cout << "  Lineitems: " << lineitem_data.size() << "\n";
            std::cout << "  Suppliers: " << supplier_data.size() << "\n";
            std::cout << "  Nations: " << nation_data.size() << "\n";
            std::cout << "  Regions: " << region_data.size() << "\n\n";
        }
        
        return success;
        
    } catch (const std::exception& e) {
        std::cerr << "Error loading TPC-H data: " << e.what() << std::endl;
        return false;
    }
}

// Optimized lookup table construction for high-performance joins
struct QueryIndexes {
    std::unordered_map<int, size_t> customer_lookup;
    std::unordered_map<int, size_t> orders_lookup;
    std::unordered_map<int, size_t> supplier_lookup;
    std::unordered_map<int, size_t> nation_lookup;
    std::unordered_map<std::string, size_t> region_lookup;
    
    QueryIndexes(const std::vector<std::map<std::string, std::string>>& customer_data,
                 const std::vector<std::map<std::string, std::string>>& orders_data,
                 const std::vector<std::map<std::string, std::string>>& supplier_data,
                 const std::vector<std::map<std::string, std::string>>& nation_data,
                 const std::vector<std::map<std::string, std::string>>& region_data) {
        
        // Build hash indexes for O(1) lookups
        for (size_t i = 0; i < customer_data.size(); ++i) {
            int key = parseInteger(customer_data[i].at("c_custkey"));
            customer_lookup[key] = i;
        }
        
        for (size_t i = 0; i < orders_data.size(); ++i) {
            int key = parseInteger(orders_data[i].at("o_orderkey"));
            orders_lookup[key] = i;
        }
        
        for (size_t i = 0; i < supplier_data.size(); ++i) {
            int key = parseInteger(supplier_data[i].at("s_suppkey"));
            supplier_lookup[key] = i;
        }
        
        for (size_t i = 0; i < nation_data.size(); ++i) {
            int key = parseInteger(nation_data[i].at("n_nationkey"));
            nation_lookup[key] = i;
        }
        
        for (size_t i = 0; i < region_data.size(); ++i) {
            region_lookup[region_data[i].at("r_name")] = i;
        }
    }
};

// High-performance worker function for parallel processing
void processLineitemChunk(
    size_t start_idx, size_t end_idx,
    const std::vector<std::map<std::string, std::string>>& lineitem_data,
    const std::vector<std::map<std::string, std::string>>& customer_data,
    const std::vector<std::map<std::string, std::string>>& orders_data,
    const std::vector<std::map<std::string, std::string>>& supplier_data,
    const std::vector<std::map<std::string, std::string>>& nation_data,
    const std::vector<std::map<std::string, std::string>>& region_data,
    const QueryIndexes& indexes,
    const std::string& r_name,
    const std::string& start_date,
    const std::string& end_date,
    std::unordered_map<std::string, double>& thread_results) {
    
    thread_results.clear();
    thread_results.reserve(25); // Typical max nations per region
    
    for (size_t i = start_idx; i < end_idx; ++i) {
        try {
            const auto& lineitem = lineitem_data[i];
            
            // Join lineitem with orders
            int order_key = parseInteger(lineitem.at("l_orderkey"));
            auto order_it = indexes.orders_lookup.find(order_key);
            if (order_it == indexes.orders_lookup.end()) continue;
            const auto& order = orders_data[order_it->second];
            
            // Date range filter
            const std::string& order_date = order.at("o_orderdate");
            if (order_date < start_date || order_date >= end_date) continue;
            
            // Join with customer
            int customer_key = parseInteger(order.at("o_custkey"));
            auto customer_it = indexes.customer_lookup.find(customer_key);
            if (customer_it == indexes.customer_lookup.end()) continue;
            const auto& customer = customer_data[customer_it->second];
            
            // Join with supplier
            int supplier_key = parseInteger(lineitem.at("l_suppkey"));
            auto supplier_it = indexes.supplier_lookup.find(supplier_key);
            if (supplier_it == indexes.supplier_lookup.end()) continue;
            const auto& supplier = supplier_data[supplier_it->second];
            
            // Same nation constraint
            if (customer.at("c_nationkey") != supplier.at("s_nationkey")) continue;
            
            // Join with nation
            int nation_key = parseInteger(supplier.at("s_nationkey"));
            auto nation_it = indexes.nation_lookup.find(nation_key);
            if (nation_it == indexes.nation_lookup.end()) continue;
            const auto& nation = nation_data[nation_it->second];
            
            // Join with region and filter
            auto region_it = indexes.region_lookup.find(r_name);
            if (region_it == indexes.region_lookup.end()) continue;
            const auto& region = region_data[region_it->second];
            
            if (parseInteger(nation.at("n_regionkey")) != parseInteger(region.at("r_regionkey"))) continue;
            
            // Calculate revenue: l_extendedprice * (1 - l_discount)
            double extended_price = parseDouble(lineitem.at("l_extendedprice"));
            double discount = parseDouble(lineitem.at("l_discount"));
            double revenue = extended_price * (1.0 - discount);
            
            // Accumulate by nation name
            thread_results[nation.at("n_name")] += revenue;
            
        } catch (const std::exception& e) {
            std::cerr << "Error processing lineitem " << i << ": " << e.what() << std::endl;
        }
    }
}

// Main query execution with industrial-grade multithreading
bool executeQuery5(const std::string& r_name, const std::string& start_date, 
                   const std::string& end_date, int num_threads,
                   const std::vector<std::map<std::string, std::string>>& customer_data,
                   const std::vector<std::map<std::string, std::string>>& orders_data,
                   const std::vector<std::map<std::string, std::string>>& lineitem_data,
                   const std::vector<std::map<std::string, std::string>>& supplier_data,
                   const std::vector<std::map<std::string, std::string>>& nation_data,
                   const std::vector<std::map<std::string, std::string>>& region_data,
                   std::map<std::string, double>& results) {
    
    if (lineitem_data.empty()) {
        std::cerr << "Error: No lineitem data available" << std::endl;
        return false;
    }
    
    std::cout << "Executing TPC-H Query 5...\n";
    std::cout << "  Target Region: " << r_name << "\n";
    std::cout << "  Date Range: " << start_date << " to " << end_date << "\n";
    std::cout << "  Processing " << lineitem_data.size() << " lineitem rows\n";
    std::cout << "  Using " << num_threads << " threads\n\n";
    
    auto start_time = std::chrono::high_resolution_clock::now();
    
    try {
        // Build optimized lookup indexes
        std::cout << "Building query indexes..." << std::endl;
        QueryIndexes indexes(customer_data, orders_data, supplier_data, nation_data, region_data);
        
        results.clear();
        
        // Calculate optimal chunk size
        size_t total_rows = lineitem_data.size();
        size_t chunk_size = std::max(MIN_CHUNK_SIZE, total_rows / static_cast<size_t>(num_threads));
        
        std::cout << "Launching " << num_threads << " worker threads (chunk size: " << chunk_size << ")..." << std::endl;
        
        // Thread management
        std::vector<std::thread> threads;
        std::vector<std::unordered_map<std::string, double>> thread_results(num_threads);
        threads.reserve(num_threads);
        
        // Launch worker threads
        for (int t = 0; t < num_threads; ++t) {
            size_t start_idx = t * chunk_size;
            size_t end_idx = (t == num_threads - 1) ? total_rows : (t + 1) * chunk_size;
            
            if (start_idx >= total_rows) break;
            
            threads.emplace_back(processLineitemChunk,
                               start_idx, end_idx,
                               std::cref(lineitem_data), std::cref(customer_data), std::cref(orders_data),
                               std::cref(supplier_data), std::cref(nation_data), std::cref(region_data),
                               std::cref(indexes), std::cref(r_name), std::cref(start_date), std::cref(end_date),
                               std::ref(thread_results[t]));
        }
        
        // Wait for completion and merge results
        for (auto& thread : threads) {
            thread.join();
        }
        
        // Aggregate thread results
        for (const auto& thread_result : thread_results) {
            for (const auto& nation_revenue : thread_result) {
                results[nation_revenue.first] += nation_revenue.second;
            }
        }
        
        auto end_time = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        
        std::cout << "\nQuery execution completed successfully\n";
        std::cout << "  Execution time: " << duration.count() << " ms\n";
        std::cout << "  Nations found: " << results.size() << "\n";
        
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Query execution error: " << e.what() << std::endl;
        return false;
    }
}

// Professional result output with formatting and validation
bool outputResults(const std::string& result_path, const std::map<std::string, double>& results) {
    if (results.empty()) {
        std::cout << "No results to output." << std::endl;
        return true;
    }
    
    try {
        // Convert to vector for sorting
        std::vector<std::pair<std::string, double>> sorted_results(results.begin(), results.end());
        
        // Sort by revenue in descending order (TPC-H Query 5 requirement)
        std::sort(sorted_results.begin(), sorted_results.end(),
                  [](const std::pair<std::string, double>& a, const std::pair<std::string, double>& b) { 
                      return a.second > b.second; 
                  });
        
        // Create output directory if needed
        size_t last_slash = result_path.find_last_of("/\\");
        if (last_slash != std::string::npos) {
            std::string dir = result_path.substr(0, last_slash);
            std::string mkdir_cmd = "mkdir -p \"" + dir + "\" 2>/dev/null";
            std::system(mkdir_cmd.c_str());
        }
        
        // Write to file
        std::ofstream file(result_path);
        if (!file.is_open()) {
            throw std::runtime_error("Cannot create output file: " + result_path);
        }
        
        // Write header
        file << "n_name|revenue\n";
        
        // Write data
        for (const auto& nation_revenue : sorted_results) {
            file << nation_revenue.first << "|" 
                 << std::fixed << std::setprecision(2) << nation_revenue.second << "\n";
        }
        
        // Console output with professional formatting
        std::cout << "\n" << std::string(70, '=') << "\n";
        std::cout << "TPC-H Query 5 Results - Revenue by Nation (Descending Order)\n";
        std::cout << std::string(70, '=') << "\n";
        std::cout << std::left << std::setw(30) << "Nation" 
                  << std::right << std::setw(20) << "Revenue" << "\n";
        std::cout << std::string(70, '-') << "\n";
        
        double total_revenue = 0.0;
        for (const auto& nation_revenue : sorted_results) {
            std::cout << std::left << std::setw(30) << nation_revenue.first 
                      << std::right << std::setw(20) << std::fixed << std::setprecision(2) 
                      << nation_revenue.second << "\n";
            total_revenue += nation_revenue.second;
        }
        
        std::cout << std::string(70, '-') << "\n";
        std::cout << std::left << std::setw(30) << "TOTAL REVENUE" 
                  << std::right << std::setw(20) << std::fixed << std::setprecision(2) 
                  << total_revenue << "\n";
        std::cout << std::string(70, '=') << "\n";
        std::cout << "Results written to: " << result_path << "\n";
        
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Output error: " << e.what() << std::endl;
        return false;
    }
}