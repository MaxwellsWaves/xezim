module top;
  int a = 0, b = 0;
  initial for (int k = 1; k < 4; k++) begin
    wait (a >= k);
    #0;
    $display("T|%0d|%0t", k, $time);
    b = k;
  end
  initial #50 $display("later");
endmodule
